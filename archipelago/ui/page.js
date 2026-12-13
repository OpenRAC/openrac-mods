// SPDX-License-Identifier: GPL-3.0-or-later
// The Archipelago mod's page in the launcher. Two tabs: the items the server has sent this slot,
// the newest first, and what each of the slot's locations holds.
//
// The client (src/ap_client.cpp) keeps the page's store file up to date while the game is
// connected, under the key "received": {version: 1, room, slot, connected, received: [{n, item,
// from, where?}], locations: [{where, item?, for?, checked}]} (src/session.cpp, Session::page). The
// page reads it with storeGet every POLL_MS (the launcher's "A mod's page", docs/port/MODS.md). The
// locations stay covered until the player asks to see them (remembered per room, "locations-shown").
"use strict";

const PROTOCOL = 1;
const STORE_KEY = "received";
const SHOWN_KEY = "locations-shown";
const POLL_MS = 1500;

// ---- the launcher's calls ----

let nextId = 1;
const waiting = new Map();

window.addEventListener("message", (e) => {
  if (e.source !== window.parent) return;
  const m = e.data;
  if (!m || m.openrac !== PROTOCOL) return;
  if (m.event === "pad") {
    if (m.down) pad(m.button);
    return;
  }
  const w = waiting.get(m.id);
  if (!w) return;
  waiting.delete(m.id);
  if (m.ok) w.resolve(m.value);
  else w.reject(new Error(String(m.error)));
});

function call(name, args = {}) {
  const id = nextId++;
  return new Promise((resolve, reject) => {
    waiting.set(id, { resolve, reject });
    window.parent.postMessage({ openrac: PROTOCOL, id, call: name, args }, "*");
  });
}

// ---- the state ----

const state = {
  page: undefined, // the stored value; null for none yet, undefined until read
  text: null, // its JSON when last read, to tell a change
  error: null,
  firstSeen: null, // {room, count} when the page opened: later items are new
  tab: "received",
  shownRoom: null, // the room whose locations the player chose to see
};

const $ = (id) => document.getElementById(id);

/** The stored value, when it is one this page knows. */
function valid(v) {
  return v && v.version === 1 && Array.isArray(v.received) && Array.isArray(v.locations) ? v : null;
}

async function poll() {
  try {
    const stored = valid(await call("storeGet", { key: STORE_KEY }));
    const text = stored ? JSON.stringify(stored) : "";
    if (text !== state.text) {
      state.text = text;
      state.page = stored;
    }
    if (state.page && (!state.firstSeen || state.firstSeen.room !== state.page.room)) {
      // A new room's items are all new to this visit only when the room changed while open.
      state.firstSeen = {
        room: state.page.room,
        count: state.firstSeen ? 0 : state.page.received.length,
      };
    }
    if (state.page === undefined) state.page = null;
    state.error = null;
  } catch (e) {
    state.error = `Could not read what the server sent: ${e.message}`;
  }
  render();
}

// ---- drawing ----

function status(p) {
  const room = p.room ? `room ${p.room}` : "a room";
  return `${p.slot || "Your slot"} in ${room} · ${p.connected ? "connected" : "not connected"}`;
}

function renderReceived() {
  const p = state.page;
  const items = p ? p.received : [];
  const list = $("list");
  const signature = state.text + "|" + (state.firstSeen ? state.firstSeen.count : "");
  if (list.dataset.signature !== signature) {
    list.dataset.signature = signature;
    list.replaceChildren(
      ...items
        .map((e) => {
          const li = document.createElement("li");
          if (state.firstSeen && e.n > state.firstSeen.count) li.className = "new";
          const num = document.createElement("span");
          num.className = "n";
          num.textContent = String(e.n);
          const what = document.createElement("span");
          what.className = "what";
          what.textContent = e.item;
          const from = document.createElement("span");
          from.className = "when";
          from.textContent = e.from === "you" ? "from your world" : `from ${e.from}`;
          const where = document.createElement("span");
          where.className = "where";
          where.textContent = e.where || (e.from === "the server" ? "the starting inventory, or a command" : "");
          li.append(num, what, from, where);
          return li;
        })
        .reverse(),
    );
  }

  const empty = $("empty");
  if (state.error) {
    empty.textContent = state.error;
  } else if (!p) {
    empty.textContent =
      "Nothing yet. Start the game with the Archipelago mod on: once it connects, the items the server sends you show here, the most recent at the top.";
  } else {
    empty.textContent = "No items received yet in this room.";
  }
  empty.hidden = !state.error && items.length > 0;

  if (state.tab === "received") {
    $("summary").textContent = p
      ? `${items.length === 1 ? "1 item" : `${items.length} items`} · ${status(p)}`
      : "";
  }
}

/** The planets in the game's level order (apworld/rac1/data.py, PLANETS): the Locations tab
 *  lists them so, and any other group (the gold weapon case, ...) after them. */
const PLANETS = [
  "Veldin", "Novalis", "Aridia", "Kerwan", "Eudora", "Rilgar", "Blarg", "Umbris", "Batalia",
  "Gaspar", "Orxon", "Pokitaru", "Hoven", "Gemlik", "Oltanis", "Quartu", "Kalebo III",
  "Drek's Fleet", "Veldin (return)",
];

/** Where a group goes: a planet by its place in the game, the rest after the planets. */
function groupRank(name) {
  const i = PLANETS.indexOf(name);
  return i >= 0 ? i : PLANETS.length;
}

/** "Novalis: gold bolt 1" belongs under "Novalis"; a name with no colon under "Other". */
function group(where) {
  const i = where.indexOf(": ");
  return i > 0 ? where.slice(0, i) : "Other";
}

function renderLocations() {
  const p = state.page;
  const cover = $("spoiler-cover");
  const note = $("spoiler-note");
  const box = $("spoiler");
  let noteText = state.error;
  if (!noteText && !p) {
    noteText = "Nothing yet. The server tells the game what your locations hold when it connects.";
  } else if (!noteText && p.locations.length === 0) {
    noteText = "The server has not named your locations yet. They show once the game connects.";
  }
  const ready = !noteText;
  const shown = ready && state.shownRoom === p.room;

  note.hidden = !noteText;
  note.textContent = noteText || "";
  cover.hidden = !ready || shown;
  box.hidden = !shown;
  $("hide").hidden = state.tab !== "spoiler" || !shown;

  if (!shown) {
    box.replaceChildren();
    box.dataset.signature = "";
    if (state.tab === "spoiler") $("summary").textContent = p ? status(p) : "";
    return;
  }

  const checked = p.locations.filter((l) => l.checked).length;
  if (state.tab === "spoiler") {
    $("summary").textContent = `${checked} of ${p.locations.length} checked · ${status(p)}`;
  }
  if (box.dataset.signature === state.text) return;
  box.dataset.signature = state.text;

  // Grouped by planet, the planets in the game's order and the other groups after them; each
  // group's places in the server's order.
  const groups = new Map();
  for (const l of p.locations) {
    const g = group(l.where);
    if (!groups.has(g)) groups.set(g, []);
    groups.get(g).push(l);
  }
  const ordered = [...groups].sort((a, b) => groupRank(a[0]) - groupRank(b[0]));
  const rows = [];
  for (const [name, places] of ordered) {
    const head = document.createElement("div");
    head.className = "head";
    head.textContent = name;
    rows.push(head);
    for (const l of places) {
      const div = document.createElement("div");
      div.className = l.checked ? "place got" : "place";
      const mark = document.createElement("span");
      mark.className = "mark";
      mark.textContent = l.checked ? "✓" : "";
      mark.title = l.checked ? "Checked" : "";
      const where = document.createElement("span");
      where.className = "where";
      where.textContent = l.where;
      const what = document.createElement("span");
      what.className = "what";
      what.textContent = l.item ? (l.for ? `${l.item} for ${l.for}` : l.item) : "not known yet";
      div.append(mark, where, what);
      rows.push(div);
    }
  }
  box.replaceChildren(...rows);
}

function render() {
  renderReceived();
  renderLocations();
}

function setTab(tab) {
  state.tab = tab;
  for (const name of ["received", "spoiler"]) {
    const on = name === tab;
    $(`tab-${name}`).setAttribute("aria-selected", String(on));
    $(`view-${name}`).hidden = !on;
  }
  $("heading").textContent = tab === "received" ? "Received items" : "Your locations";
  render();
}

// ---- the controls ----

$("tab-received").addEventListener("click", () => setTab("received"));
$("tab-spoiler").addEventListener("click", () => setTab("spoiler"));

$("reveal").addEventListener("click", async () => {
  if (!state.page) return;
  state.shownRoom = state.page.room;
  render();
  try {
    await call("storeSet", { key: SHOWN_KEY, value: state.shownRoom });
  } catch {
    // Shown for this visit only.
  }
});

$("hide").addEventListener("click", async () => {
  state.shownRoom = null;
  render();
  try {
    await call("storeSet", { key: SHOWN_KEY, value: null });
  } catch {
    // Hidden for this visit only.
  }
});

$("close").addEventListener("click", () => {
  window.parent.postMessage({ openrac: PROTOCOL, id: nextId++, call: "close" }, "*");
});

/** A controller's buttons: up and down scroll, prev and next change the tab. */
function pad(button) {
  if (button === "up" || button === "down") {
    window.scrollBy({ top: button === "up" ? -120 : 120, behavior: "smooth" });
  } else if (button === "prev") {
    setTab("received");
  } else if (button === "next") {
    setTab("spoiler");
  }
}

// ---- start ----

(async () => {
  try {
    const shown = await call("storeGet", { key: SHOWN_KEY });
    if (typeof shown === "string") state.shownRoom = shown;
  } catch {
    // Covered.
  }
  await poll();
  setInterval(poll, POLL_MS);
})();
