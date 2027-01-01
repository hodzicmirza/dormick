// Tests for the web app (web/index.html). Run: node tests/test_web.js
//
// The page is one file, so we cut out the parts that do not need a browser
// (the protocol and the voice leveler) and run them here.
"use strict";
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const html = fs.readFileSync(path.join(__dirname, "..", "web", "index.html"), "utf8");
const script = /<script>([\s\S]*?)<\/script>/.exec(html)[1];

// Returns the code between two "// ----- name --" headings.
function section(name) {
  const start = script.search(new RegExp("// -+ " + name + " --"));
  if (start < 0) throw new Error("web/index.html has no section '" + name + "'");
  const rest = script.slice(start + 10);
  const end = rest.search(/\n\/\/ -{10,} /);
  return rest.slice(rest.indexOf("\n"), end < 0 ? undefined : end);
}

const web = vm.runInNewContext(
  section("protocol") + section("leveler") + "\n({ Writer, decode, T, VoiceLeveler })",
  { TextEncoder, TextDecoder, Uint8Array, Float32Array, Math });

let failed = 0;
function test(name, fn) {
  try { fn(); console.log("[  OK   ] " + name); } catch (e) { failed++; console.log("[ FAIL  ] " + name + ": " + e.message); }
}
function check(cond, text) { if (!cond) throw new Error(text); }

const db = (pcm) => 10 * Math.log10(pcm.reduce((s, v) => s + v * v, 0) / pcm.length + 1e-12);

// The same "speech" as in tests/test_audio.cpp.
function speech(frame, freq, amp) {
  const pcm = new Float32Array(960);
  for (let i = 0; i < 960; i++) {
    const t = (frame * 960 + i) / 48000;
    pcm[i] = t % 1 > 0.8 ? 0 : amp * Math.sin(2 * Math.PI * freq * t) * (0.6 + 0.4 * Math.sin(8 * Math.PI * t));
  }
  return pcm;
}
function leveled(lev, amp, seconds) {
  const last = [];
  for (let f = 0; f < seconds * 50; f++) {
    const pcm = speech(f, 220, amp);
    lev.process(pcm);
    if (f >= (seconds - 1) * 50) last.push(...pcm);
  }
  return db(last);
}

test("protocol_example_from_the_docs", () => {
  const bytes = new web.Writer(web.T.Join).u8(4).str8("secret").done();
  check(Buffer.from(bytes).toString("hex") === "020406736563726574", "Join(4, \"secret\") is wrong");
});

test("five_people_sound_equally_loud", () => {
  const levels = [-38, -30, -22, -12, -3].map((d) => leveled(new web.VoiceLeveler(), Math.pow(10, d / 20), 4));
  console.log("  " + levels.map((l) => l.toFixed(1) + " dB").join(", "));
  check(Math.max(...levels) - Math.min(...levels) < 2, "people are not equally loud");
  // The desktop app ends at the same level (test_audio prints about -22.3 dB).
  check(Math.abs(levels[0] + 22.3) < 1, "the level differs from the desktop app");
});

test("background_noise_is_not_boosted", () => {
  const lev = new web.VoiceLeveler();
  leveled(lev, 0.1, 3);
  const gain = lev.gainDb;
  for (let f = 0; f < 500; f++) lev.process(speech(f, 1000, 0.0005));
  check(Math.abs(lev.gainDb - gain) < 0.5, "the gain moved during silence");
});

test("sudden_shout_stays_in_range", () => {
  const lev = new web.VoiceLeveler();
  leveled(lev, 0.02, 3);
  const pcm = speech(0, 220, 1);
  lev.process(pcm);
  check(pcm.every((v) => Math.abs(v) <= 1), "over full scale");
});

console.log(failed ? failed + " failed" : "all passed");
process.exit(failed ? 1 : 0);
