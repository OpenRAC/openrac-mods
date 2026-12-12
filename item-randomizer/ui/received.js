// SPDX-License-Identifier: GPL-3.0-or-later
// The item randomizer's page in the launcher. Two tabs: what the player has received, the newest
// first, and the spoiler log of the seed the last game started with.
//
// Received:
// Each time the mod gives a reward it adds a line to received.txt in its data folder (src/paths.h,
// rando_received_line): the time in seconds, the seed's code, the place and what it gave,
// tab-separated. It also writes the file's end into this page's store, as {version: 1, lines}
// under the key "received" (Going Commando's: received-rac2.txt, "received-rac2"), which the page
// reads with storeGet every POLL_MS (the launcher's
// "A mod's page", docs/port/MODS.md). It shows the lines of one seed, or all of them, newest first.
//
// Spoiler: at each start the mod stores {version: 1, seed, text} under "spoiler-<game>", the text
// null when the spoiler_log setting is off. The page keeps it covered until the player asks to see
// it (remembered per seed under "spoiler-shown"), and ticks the places that have given their item.
"use strict";

const PROTOCOL = 1;
// Ratchet & Clank's list is "received", Going Commando's "received-rac2" (the page shows the game whose
// Mods tab opened it).
const receivedKey = () => (state.game === "rac2" ? "received-rac2" : "received");
const POLL_MS = 1500;
const LATEST = "@latest";
const ALL = "@all";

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

// ---- the file ----

/** received.txt's lines as entries, in the order received (oldest first). */
function parse(text) {
  const out = [];
  for (const raw of text.split(/\r?\n/)) {
    const f = raw.split("\t");
    if (f.length < 4) continue;
    const when = Number(f[0]);
    if (!Number.isFinite(when)) continue;
    out.push({ when, seed: f[1], where: f[2], what: f.slice(3).join(" ").trim() });
  }
  return out;
}

// ---- the state ----

const state = {
  entries: [], // all of the file's, oldest first
  lines: null, // the stored lines when last read
  clearedBefore: 0, // entries at or before this time are hidden (Clear)
  shownFrom: null, // how many entries there were when the page opened: later ones are new
  pick: LATEST,
  error: null,
  tab: "received",
  game: "rac1",
  spoiler: undefined, // the stored spoiler: {seed, text}, null for none yet; undefined until read
  spoilerError: null,
  shownSeed: null, // the seed whose spoiler the player chose to see
};

const $ = (id) => document.getElementById(id);

async function poll() {
  try {
    const stored = await call("storeGet", { key: receivedKey() });
    const lines = stored && stored.version === 1 && typeof stored.lines === "string" ? stored.lines : "";
    if (lines !== state.lines) {
      state.lines = lines;
      state.entries = parse(lines);
    }
    if (state.shownFrom === null) state.shownFrom = state.entries.length;
    state.error = null;
  } catch (e) {
    state.error = `Could not read the received items: ${e.message}`;
  }
  try {
    const s = await call("storeGet", { key: `spoiler-${state.game}` });
    state.spoiler =
      s && s.version === 1 && typeof s.seed === "string"
        ? { seed: s.seed, text: typeof s.text === "string" ? s.text : null }
        : null;
    state.spoilerError = null;
  } catch (e) {
    state.spoilerError = `Could not read the spoiler log: ${e.message}`;
  }
  render();
}

// ---- the spoiler ----

/** One of the spoiler log's lines that names a place and what it gives: "  Novalis: gold bolt 1
 *  a gold bolt", with "* " before a reward that opens the way. */
const PLACE_LINE = /^ {2}(\S.*?) {2,}(\* )?(\S.*)$/;

function renderSpoiler() {
  const sp = state.spoiler;
  const cover = $("spoiler-cover");
  const note = $("spoiler-note");
  const box = $("spoiler");
  const hide = $("hide");
  let noteText = state.spoilerError;

  if (!noteText && sp === null) {
    noteText =
      "No spoiler yet. Start a game with the item randomizer on, and its seed's spoiler log shows here.";
  } else if (!noteText && sp && sp.text === null) {
    noteText = `The Spoiler log setting is off for seed ${sp.seed}. Turn it on in the mod's settings and start the game again.`;
  }
  const ready = !noteText && sp !== undefined && sp !== null;
  const shown = ready && state.shownSeed === sp.seed;

  note.hidden = !noteText;
  note.textContent = noteText || "";
  cover.hidden = !ready || shown;
  box.hidden = !shown;
  hide.hidden = state.tab !== "spoiler" || !shown;

  if (state.tab === "spoiler") {
    $("summary").textContent = sp ? `Seed ${sp.seed}` : "";
  }
  if (!shown) {
    box.replaceChildren();
    box.dataset.signature = "";
    return;
  }

  // The places this seed has given, ticked.
  const got = new Set(
    state.entries.filter((e) => e.seed === sp.seed).map((e) => e.where),
  );
  const signature = `${sp.seed}|${sp.text.length}|${got.size}`;
  if (box.dataset.signature === signature) {
    if (state.tab === "spoiler") $("summary").textContent = box.dataset.summary;
    return;
  }
  box.dataset.signature = signature;

  // Counted once each: the playthrough at the end names the places again.
  const places = new Set();
  const found = new Set();
  const rows = sp.text.split(/\r?\n/).map((line) => {
    const div = document.createElement("div");
    const m = PLACE_LINE.exec(line);
    if (!m) {
      // A planet's or a section's name is a heading; "Seed code   ..." and the like keep their columns.
      div.className = line.trim() === "" ? "gap" : /^\S/.test(line) && !/\S {2,}\S/.test(line) ? "head" : "text";
      div.textContent = line;
      return div;
    }
    places.add(m[1]);
    const have = got.has(m[1]);
    if (have) found.add(m[1]);
    div.className = have ? "place got" : "place";
    const mark = document.createElement("span");
    mark.className = "mark";
    mark.textContent = have ? "✓" : "";
    mark.title = have ? "Received" : "";
    const where = document.createElement("span");
    where.className = "where";
    where.textContent = m[1];
    const what = document.createElement("span");
    what.className = m[2] ? "what key" : "what";
    what.textContent = m[3];
    if (m[2]) what.title = "Opens the way";
    div.append(mark, where, what);
    return div;
  });
  box.replaceChildren(...rows);
  box.dataset.summary = `Seed ${sp.seed} · ${found.size} of ${places.size} places found`;
  if (state.tab === "spoiler") $("summary").textContent = box.dataset.summary;
}

function setTab(tab) {
  state.tab = tab;
  for (const name of ["received", "spoiler"]) {
    const on = name === tab;
    $(`tab-${name}`).setAttribute("aria-selected", String(on));
    $(`view-${name}`).hidden = !on;
  }
  $("heading").textContent = tab === "received" ? "Received items" : "Spoiler log";
  $("seed-label").hidden = tab !== "received";
  $("clear").hidden = tab !== "received";
  render();
}

/** The seeds in the file, the most recently played first, with their counts. */
function seeds(visible) {
  const last = new Map();
  const count = new Map();
  visible.forEach((e, i) => {
    last.set(e.seed, i);
    count.set(e.seed, (count.get(e.seed) || 0) + 1);
  });
  return [...last.keys()]
    .sort((a, b) => last.get(b) - last.get(a))
    .map((seed) => ({ seed, count: count.get(seed) }));
}

function ago(when) {
  const s = Math.max(0, Math.round(Date.now() / 1000 - when));
  if (s < 45) return "just now";
  if (s < 3600) return `${Math.round(s / 60)} min ago`;
  if (s < 86400) return `${Math.round(s / 3600)} h ago`;
  return new Date(when * 1000).toLocaleString();
}

function render() {
  const indexed = state.entries.map((e, i) => ({ ...e, i }));
  const visible = indexed.filter((e) => e.when > state.clearedBefore);
  const known = seeds(visible);
  const latest = known.length ? known[0].seed : null;

  // The seed picker: the latest seed (follows a new one), each seed, or all of them.
  const select = $("seed");
  const options = [
    [LATEST, latest ? `Current (${latest})` : "Current"],
    ...known.map((k) => [k.seed, `${k.seed} · ${k.count}`]),
    [ALL, "All seeds"],
  ];
  const signature = options.map((o) => o.join("=")).join("|");
  if (select.dataset.signature !== signature) {
    select.replaceChildren(
      ...options.map(([value, label]) => {
        const o = document.createElement("option");
        o.value = value;
        o.textContent = label;
        return o;
      }),
    );
    select.dataset.signature = signature;
  }
  if (![...select.options].some((o) => o.value === state.pick)) state.pick = LATEST;
  select.value = state.pick;

  const seed = state.pick === LATEST ? latest : state.pick;
  const shown = state.pick === ALL ? visible : visible.filter((e) => e.seed === seed);

  // Newest first, numbered in the order they came.
  const list = $("list");
  list.replaceChildren(
    ...shown
      .map((e, n) => {
        const li = document.createElement("li");
        if (state.shownFrom !== null && e.i >= state.shownFrom) li.className = "new";
        const num = document.createElement("span");
        num.className = "n";
        num.textContent = String(n + 1);
        const what = document.createElement("span");
        what.className = "what";
        what.textContent = e.what;
        const when = document.createElement("span");
        when.className = "when";
        when.textContent = ago(e.when);
        when.title = new Date(e.when * 1000).toLocaleString();
        const where = document.createElement("span");
        where.className = "where";
        where.textContent = state.pick === ALL ? `${e.where} · ${e.seed}` : e.where;
        li.append(num, what, when, where);
        return li;
      })
      .reverse(),
  );

  if (state.tab === "received") {
    $("summary").textContent = state.error
      ? ""
      : shown.length === 1
        ? "1 item received"
        : `${shown.length} items received`;
  }
  $("error").hidden = !state.error;
  $("error").textContent = state.error || "";
  $("empty").hidden = Boolean(state.error) || shown.length > 0;

  renderSpoiler();
}

// ---- the controls ----

$("seed").addEventListener("change", (e) => {
  state.pick = e.target.value;
  render();
});

$("clear").addEventListener("click", async () => {
  const newest = state.entries.length ? state.entries[state.entries.length - 1].when : 0;
  state.clearedBefore = Math.max(newest, Math.floor(Date.now() / 1000));
  render();
  try {
    await call("storeSet", { key: `${receivedKey()}-cleared`, value: state.clearedBefore });
  } catch {
    // Kept for this visit only.
  }
});

$("tab-received").addEventListener("click", () => setTab("received"));
$("tab-spoiler").addEventListener("click", () => setTab("spoiler"));

$("reveal").addEventListener("click", async () => {
  if (!state.spoiler) return;
  state.shownSeed = state.spoiler.seed;
  render();
  try {
    await call("storeSet", { key: "spoiler-shown", value: state.shownSeed });
  } catch {
    // Shown for this visit only.
  }
});

$("hide").addEventListener("click", async () => {
  state.shownSeed = null;
  render();
  try {
    await call("storeSet", { key: "spoiler-shown", value: null });
  } catch {
    // Hidden for this visit only.
  }
});

$("close").addEventListener("click", () => {
  window.parent.postMessage({ openrac: PROTOCOL, id: nextId++, call: "close" }, "*");
});

/** A controller's buttons: up and down scroll; prev and next change the seed on Received, and go
 *  back to Received from the spoiler. */
function pad(button) {
  if (button === "up" || button === "down") {
    window.scrollBy({ top: button === "up" ? -120 : 120, behavior: "smooth" });
  } else if (state.tab === "spoiler" && button === "prev") {
    setTab("received");
  } else if (state.tab === "received" && button === "next" && $("seed").selectedIndex === $("seed").options.length - 1) {
    setTab("spoiler");
  } else if (button === "prev" || button === "next") {
    const select = $("seed");
    const i = select.selectedIndex + (button === "prev" ? -1 : 1);
    if (i >= 0 && i < select.options.length) {
      select.selectedIndex = i;
      state.pick = select.value;
      render();
    }
  }
}

// ---- start ----

(async () => {
  try {
    const info = await call("info");
    if (info && typeof info.game === "string" && info.game) state.game = info.game.split("-")[0];
  } catch {
    // RAC1's, the default.
  }
  try {
    const cleared = await call("storeGet", { key: `${receivedKey()}-cleared` });
    if (typeof cleared === "number") state.clearedBefore = cleared;
  } catch {
    // Nothing cleared.
  }
  try {
    const seen = await call("storeGet", { key: "spoiler-shown" });
    if (typeof seen === "string") state.shownSeed = seen;
  } catch {
    // Covered.
  }
  await poll();
  setInterval(poll, POLL_MS);
})();
