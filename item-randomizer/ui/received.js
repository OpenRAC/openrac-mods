// SPDX-License-Identifier: GPL-3.0-or-later
// The item randomizer's page in the launcher. Three tabs: what the player has received, the newest
// first, the spoiler log of the seed the last game started with, and the log's playthrough.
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
//
// Playthrough: the log's last section, in a tab of its own: Ratchet & Clank's "A playthrough",
// its places under "Sphere N" headings, or Going Commando's "A way through", each place's line
// "  N. Place: Reward". Covered too (per seed, "playthrough-shown"), its places ticked the same way.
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
  playShownSeed: null, // the seed whose playthrough the player chose to see
};

const TABS = ["received", "spoiler", "playthrough"];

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

/** The heading that starts a log's playthrough: Ratchet & Clank's or Going Commando's. */
const PLAY_HEAD = /^(A playthrough|A way through)\b/;

/** A spoiler log's text split into what comes before its playthrough and the playthrough. */
function splitSpoiler(text) {
  const lines = text.split(/\r?\n/);
  const at = lines.findIndex((l) => PLAY_HEAD.test(l));
  return at < 0 ? { main: lines, play: [] } : { main: lines.slice(0, at), play: lines.slice(at) };
}

/** The playthrough's steps: [{places: [{where, what}]}]. Ratchet & Clank's places come under
 *  "Sphere N" and read like the log's other places; Going Commando's read "  N. Place: Reward". */
function playSteps(play) {
  const steps = [];
  const byNumber = new Map();
  let sphere = null;
  for (const line of play) {
    if (/^Sphere \d+$/.test(line.trim()) && /^\S/.test(line)) {
      sphere = { places: [] };
      steps.push(sphere);
      continue;
    }
    const numbered = /^ +(\d+)\. (.*)$/.exec(line);
    if (numbered) {
      const text = numbered[2];
      const cut = text.lastIndexOf(": ");
      let step = byNumber.get(numbered[1]);
      if (!step) {
        step = { places: [] };
        byNumber.set(numbered[1], step);
        steps.push(step);
      }
      step.places.push(cut > 0 ? { where: text.slice(0, cut), what: text.slice(cut + 2) } : { where: text, what: "" });
      continue;
    }
    const m = PLACE_LINE.exec(line);
    if (m && sphere) sphere.places.push({ where: m[1], what: m[3] });
  }
  return steps.filter((s) => s.places.length > 0);
}

/** A place's row: a tick when it has given its item, where, and what. */
function placeRow(where, what, have, key) {
  const div = document.createElement("div");
  div.className = have ? "place got" : "place";
  const mark = document.createElement("span");
  mark.className = "mark";
  mark.textContent = have ? "✓" : "";
  mark.title = have ? "Received" : "";
  const w = document.createElement("span");
  w.className = "where";
  w.textContent = where;
  const t = document.createElement("span");
  t.className = key ? "what key" : "what";
  t.textContent = what;
  if (key) t.title = "Opens the way";
  div.append(mark, w, t);
  return div;
}

/** What the spoiler tabs say instead of the log, or null when there is a log to show. */
function spoilerNote(sp) {
  if (state.spoilerError) return state.spoilerError;
  if (sp === null) {
    return "No spoiler yet. Start a game with the item randomizer on, and its seed's spoiler log shows here.";
  }
  if (sp && sp.text === null) {
    return `The Spoiler log setting is off for seed ${sp.seed}. Turn it on in the mod's settings and start the game again.`;
  }
  return null;
}

function renderSpoiler() {
  const sp = state.spoiler;
  const cover = $("spoiler-cover");
  const note = $("spoiler-note");
  const box = $("spoiler");
  const hide = $("hide");
  const noteText = spoilerNote(sp);
  const ready = !noteText && sp !== undefined && sp !== null;
  const shown = ready && state.shownSeed === sp.seed;

  note.hidden = !noteText;
  note.textContent = noteText || "";
  cover.hidden = !ready || shown;
  box.hidden = !shown;
  if (state.tab === "spoiler") hide.hidden = !shown;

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

  // The playthrough has its own tab. Counted once each, in case a place is named twice.
  const places = new Set();
  const found = new Set();
  const { main } = splitSpoiler(sp.text);
  while (main.length && main[main.length - 1].trim() === "") main.pop();
  const rows = main.map((line) => {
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
    return placeRow(m[1], m[3], have, Boolean(m[2]));
  });
  box.replaceChildren(...rows);
  box.dataset.summary = `Seed ${sp.seed} · ${found.size} of ${places.size} places found`;
  if (state.tab === "spoiler") $("summary").textContent = box.dataset.summary;
}

function renderPlaythrough() {
  const sp = state.spoiler;
  const on = state.tab === "playthrough";
  const cover = $("play-cover");
  const note = $("play-note");
  const box = $("playthrough");
  let noteText = spoilerNote(sp);
  const steps = !noteText && sp ? playSteps(splitSpoiler(sp.text).play) : [];
  if (!noteText && sp && steps.length === 0) {
    noteText = `Seed ${sp.seed}'s spoiler log has no playthrough.`;
  }
  const ready = !noteText && sp !== undefined && sp !== null;
  const shown = ready && state.playShownSeed === sp.seed;

  note.hidden = !noteText;
  note.textContent = noteText || "";
  cover.hidden = !ready || shown;
  box.hidden = !shown;
  if (on) $("hide").hidden = !shown;

  if (on) $("summary").textContent = sp ? `Seed ${sp.seed}` : "";
  if (!shown) {
    box.replaceChildren();
    box.dataset.signature = "";
    return;
  }

  const got = new Set(state.entries.filter((e) => e.seed === sp.seed).map((e) => e.where));
  const places = steps.reduce((n, s) => n + s.places.length, 0);
  const found = steps.reduce((n, s) => n + s.places.filter((p) => got.has(p.where)).length, 0);
  box.dataset.summary = `Seed ${sp.seed} · ${steps.length} steps · ${found} of ${places} places found`;
  if (on) $("summary").textContent = box.dataset.summary;
  const signature = `${sp.seed}|${sp.text.length}|${got.size}`;
  if (box.dataset.signature === signature) return;
  box.dataset.signature = signature;

  const rows = [];
  steps.forEach((s, i) => {
    const head = document.createElement("div");
    head.className = "head";
    head.textContent = `Step ${i + 1}`;
    rows.push(head);
    for (const p of s.places) rows.push(placeRow(p.where, p.what, got.has(p.where), false));
  });
  box.replaceChildren(...rows);
}

function setTab(tab) {
  state.tab = tab;
  for (const name of TABS) {
    const on = name === tab;
    $(`tab-${name}`).setAttribute("aria-selected", String(on));
    $(`view-${name}`).hidden = !on;
  }
  $("heading").textContent =
    tab === "received" ? "Received items" : tab === "spoiler" ? "Spoiler log" : "Playthrough";
  $("hide").textContent = tab === "playthrough" ? "Hide playthrough" : "Hide spoiler";
  if (tab === "received") $("hide").hidden = true;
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
  renderPlaythrough();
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
$("tab-playthrough").addEventListener("click", () => setTab("playthrough"));

$("play-reveal").addEventListener("click", async () => {
  if (!state.spoiler) return;
  state.playShownSeed = state.spoiler.seed;
  render();
  try {
    await call("storeSet", { key: "playthrough-shown", value: state.playShownSeed });
  } catch {
    // Shown for this visit only.
  }
});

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
  const play = state.tab === "playthrough";
  if (play) state.playShownSeed = null;
  else state.shownSeed = null;
  render();
  try {
    await call("storeSet", { key: play ? "playthrough-shown" : "spoiler-shown", value: null });
  } catch {
    // Hidden for this visit only.
  }
});

$("close").addEventListener("click", () => {
  window.parent.postMessage({ openrac: PROTOCOL, id: nextId++, call: "close" }, "*");
});

/** A controller's buttons: up and down scroll; prev and next change the seed on Received, and
 *  move between the tabs after it. */
function pad(button) {
  if (button === "up" || button === "down") {
    window.scrollBy({ top: button === "up" ? -120 : 120, behavior: "smooth" });
  } else if (state.tab !== "received" && (button === "prev" || button === "next")) {
    const i = TABS.indexOf(state.tab) + (button === "prev" ? -1 : 1);
    setTab(TABS[Math.min(i, TABS.length - 1)]);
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
    const playSeen = await call("storeGet", { key: "playthrough-shown" });
    if (typeof playSeen === "string") state.playShownSeed = playSeen;
  } catch {
    // Covered.
  }
  await poll();
  setInterval(poll, POLL_MS);
})();
