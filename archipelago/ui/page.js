// SPDX-License-Identifier: GPL-3.0-or-later
// The Archipelago mod's page in the launcher. Three tabs: the items the server has sent this slot,
// the newest first, what each of the slot's locations holds, and the room's playthrough.
//
// The client (src/ap_client.cpp) keeps the page's store file up to date while the game is
// connected, under the key "received": {version: 1, room, slot, connected, received: [{n, item,
// from, where?}], locations: [{where, item?, for?, checked}]} (src/session.cpp, Session::page). The
// page reads it with storeGet every POLL_MS (the launcher's "A mod's page", docs/port/MODS.md). The
// locations stay covered until the player asks to see them (remembered per room, "locations-shown").
//
// The playthrough: once a room, the client looks for the room's spoiler log where the Archipelago
// host leaves it and stores its Playthrough section under "playthrough": {version: 1, room, file,
// looked, text} (text null when none was found; src/ap_client.cpp, write_playthrough). For a room
// hosted elsewhere the player can load the spoiler file here; the page keeps its section under
// "playthrough-file": {version: 1, room, name, text}. Covered too ("playthrough-shown").
"use strict";

const PROTOCOL = 1;
const STORE_KEY = "received";
const SHOWN_KEY = "locations-shown";
const PLAY_KEY = "playthrough";
const PLAY_FILE_KEY = "playthrough-file";
const PLAY_SHOWN_KEY = "playthrough-shown";
const TABS = ["received", "spoiler", "playthrough"];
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
  found: null, // the client's playthrough store: {room, file, looked, text}, null for none
  loaded: null, // the loaded spoiler's: {room, name, text}, null for none
  playShownRoom: null, // the room whose playthrough the player chose to see
  playError: null,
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
  try {
    const f = await call("storeGet", { key: PLAY_KEY });
    state.found = f && f.version === 1 && typeof f.room === "string" ? f : null;
    const l = await call("storeGet", { key: PLAY_FILE_KEY });
    state.loaded = l && l.version === 1 && typeof l.text === "string" ? l : null;
  } catch (e) {
    state.playError = `Could not read the playthrough: ${e.message}`;
  }
  render();
}

// ---- the playthrough ----

/** The Playthrough section of a spoiler log, as src/session.cpp's playthrough_section reads it:
 *  the lines after "Playthrough:" up to the next heading; null when it has none. */
function playthroughSection(spoiler) {
  const lines = spoiler.split(/\r?\n/);
  const start = lines.indexOf("Playthrough:");
  if (start < 0) return null;
  const out = [];
  for (const line of lines.slice(start + 1)) {
    if (line !== "" && !/^[ \t]/.test(line) && !/^\d+: \{$/.test(line) && line !== "}") break;
    out.push(line);
  }
  return out.join("\n").trim();
}

/** The steps of a Playthrough section: [{n, places: [{where, what}]}], the empty ones left out. A
 *  place's line is "  Location: Item", each with " (Player)" after it in a multiworld. */
function steps(section) {
  const out = [];
  let step = null;
  for (const line of section.split("\n")) {
    const head = /^(\d+): \{$/.exec(line);
    if (head) {
      step = { n: Number(head[1]), places: [] };
      out.push(step);
    } else if (step && /^\s+\S/.test(line)) {
      const text = line.trim();
      const cut = text.lastIndexOf(": ");
      step.places.push(cut > 0 ? { where: text.slice(0, cut), what: text.slice(cut + 2) } : { where: text, what: "" });
    }
  }
  return out.filter((s) => s.places.length > 0);
}

/** The room the page is about: the connected one, else the one the client last looked up. */
function currentRoom() {
  if (state.page && state.page.room) return state.page.room;
  return state.found ? state.found.room : null;
}

/** The playthrough to show: the room's spoiler the client found, else one loaded for the room. */
function playthrough() {
  const room = currentRoom();
  if (state.found && state.found.room === room && typeof state.found.text === "string" && state.found.text) {
    return { room, text: state.found.text, source: `From ${state.found.file}` };
  }
  if (state.loaded && (state.loaded.room === room || !room)) {
    return { room: state.loaded.room, text: state.loaded.text, source: `From ${state.loaded.name}, loaded on this page` };
  }
  return null;
}

function renderPlaythrough() {
  const on = state.tab === "playthrough";
  const play = playthrough();
  const room = currentRoom();
  const cover = $("play-cover");
  const note = $("play-note");
  const box = $("playthrough");
  const source = $("play-source");

  let noteText = state.playError;
  if (!noteText && !play) {
    if (state.found && state.found.room === room && state.found.text === "") {
      noteText = `The spoiler log ${state.found.file} has no playthrough in it.`;
    } else if (state.found && state.found.room === room) {
      noteText = state.found.looked
        ? `No spoiler log for room ${room} in ${state.found.looked}. The Archipelago host leaves it there as AP_${room}\\AP_${room}_Spoiler.txt; for a room hosted elsewhere, load its spoiler file (the room's page offers it when the game was made with one).`
        : `The mod has no folder to look for room ${room}'s spoiler log in: set Spoiler folder in its settings, or load the spoiler file.`;
    } else {
      noteText =
        "Nothing yet. Once the game connects, the mod looks for the room's spoiler log in Archipelago's output folder. Or load the spoiler file.";
    }
  }
  const shown = !noteText && play && state.playShownRoom === play.room;

  note.hidden = !noteText;
  note.textContent = noteText || "";
  cover.hidden = !!noteText || shown;
  box.hidden = !shown;
  source.hidden = !shown;
  source.textContent = shown ? play.source : "";
  $("load").hidden = !on;
  if (on) $("hide").hidden = !shown;

  if (on) {
    $("summary").textContent = room ? `Room ${room}` : "";
  }
  if (!shown) {
    box.replaceChildren();
    box.dataset.signature = "";
    return;
  }

  // The slot's locations, ticked when checked: by name, or by name and " (slot)" in a multiworld.
  const checked = new Set();
  const slot = state.page && state.page.slot ? ` (${state.page.slot})` : null;
  for (const l of state.page ? state.page.locations : []) {
    if (l.checked) checked.add(l.where);
  }
  const isChecked = (where) => checked.has(where) || (slot && where.endsWith(slot) && checked.has(where.slice(0, -slot.length)));

  const list = steps(play.text);
  const places = list.reduce((n, s) => n + s.places.length, 0);
  const done = list.reduce((n, s) => n + s.places.filter((p) => isChecked(p.where)).length, 0);
  if (on) {
    $("summary").textContent = `${list.length} steps · ${done} of ${places} places checked · room ${play.room}`;
  }
  const signature = `${play.room}|${play.text.length}|${done}`;
  if (box.dataset.signature === signature) return;
  box.dataset.signature = signature;

  const rows = [];
  list.forEach((s, i) => {
    const head = document.createElement("div");
    head.className = "head";
    head.textContent = `Step ${i + 1}`;
    rows.push(head);
    for (const p of s.places) {
      const got = isChecked(p.where);
      const div = document.createElement("div");
      div.className = got ? "place got" : "place";
      const mark = document.createElement("span");
      mark.className = "mark";
      mark.textContent = got ? "✓" : "";
      mark.title = got ? "Checked" : "";
      const where = document.createElement("span");
      where.className = "where";
      where.textContent = p.where;
      const what = document.createElement("span");
      what.className = "what";
      what.textContent = p.what;
      div.append(mark, where, what);
      rows.push(div);
    }
  });
  box.replaceChildren(...rows);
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
  renderPlaythrough();
}

function setTab(tab) {
  state.tab = tab;
  for (const name of TABS) {
    const on = name === tab;
    $(`tab-${name}`).setAttribute("aria-selected", String(on));
    $(`view-${name}`).hidden = !on;
  }
  $("heading").textContent =
    tab === "received" ? "Received items" : tab === "spoiler" ? "Your locations" : "Playthrough";
  $("hide").textContent = tab === "playthrough" ? "Hide playthrough" : "Hide locations";
  render();
}

// ---- the controls ----

$("tab-received").addEventListener("click", () => setTab("received"));
$("tab-spoiler").addEventListener("click", () => setTab("spoiler"));
$("tab-playthrough").addEventListener("click", () => setTab("playthrough"));

$("play-reveal").addEventListener("click", async () => {
  const play = playthrough();
  if (!play) return;
  state.playShownRoom = play.room;
  render();
  try {
    await call("storeSet", { key: PLAY_SHOWN_KEY, value: state.playShownRoom });
  } catch {
    // Shown for this visit only.
  }
});

$("load").addEventListener("click", () => {
  state.playError = null;
  $("file").click();
});

$("file").addEventListener("change", async () => {
  const file = $("file").files[0];
  $("file").value = "";
  if (!file) return;
  try {
    const section = playthroughSection(await file.text());
    if (!section) {
      state.playError = `${file.name} has no playthrough in it. Load the room's spoiler log (…_Spoiler.txt).`;
      render();
      return;
    }
    const room = currentRoom();
    state.loaded = { version: 1, room, name: file.name, text: section.slice(0, 900000) };
    state.playError = null;
    // Loaded on purpose, so shown at once.
    state.playShownRoom = room;
    render();
    await call("storeSet", { key: PLAY_FILE_KEY, value: state.loaded });
    await call("storeSet", { key: PLAY_SHOWN_KEY, value: room });
  } catch (e) {
    state.playError = `Could not load ${file.name}: ${e.message}`;
    render();
  }
});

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
  const play = state.tab === "playthrough";
  if (play) state.playShownRoom = null;
  else state.shownRoom = null;
  render();
  try {
    await call("storeSet", { key: play ? PLAY_SHOWN_KEY : SHOWN_KEY, value: null });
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
  } else if (button === "prev" || button === "next") {
    const i = TABS.indexOf(state.tab) + (button === "prev" ? -1 : 1);
    setTab(TABS[Math.min(Math.max(i, 0), TABS.length - 1)]);
  }
}

// ---- start ----

(async () => {
  try {
    const shown = await call("storeGet", { key: SHOWN_KEY });
    if (typeof shown === "string") state.shownRoom = shown;
    const playShown = await call("storeGet", { key: PLAY_SHOWN_KEY });
    if (typeof playShown === "string") state.playShownRoom = playShown;
  } catch {
    // Covered.
  }
  await poll();
  setInterval(poll, POLL_MS);
})();
