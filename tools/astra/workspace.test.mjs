import { test } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { workspace, checkTool } from "./workspace.mjs";

const text = r => r.content.map(c => c.text).join("\n");
const pick = (tools, name) => tools.find(t => t.name === name);
// A Windows junction also works without symlink privileges.
const dirLink = (target, at) => fs.symlinkSync(target, at, process.platform === "win32" ? "junction" : "dir");

function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "ws-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  fs.mkdirSync(path.join(root, "src"));
  fs.writeFileSync(path.join(root, "src/a.txt"), "alpha\nneedle here\n");
  fs.writeFileSync(path.join(root, "src/ro.txt"), "read only\n");
  fs.writeFileSync(path.join(root, "loose.txt"), "outside scope\n");
  return root;
}

// Denial may surface as a thrown error or as an isError tool result.
async function denied(run) {
  let r;
  try { r = await run; } catch (e) { return assert.match(String(e?.message ?? e), /scope|read-only|outside|linked/i); }
  assert.ok(r.isError, "expected denial, got: " + text(r));
}

test("search and read the fixture", async t => {
  const root = fixture(t);
  const tools = workspace(root, ["src"], ["src/a.txt"]);
  const search = pick(tools, "search"), read = pick(tools, "read");
  assert.match(text(await search.execute("1", { text: "needle" })), /src\/a\.txt:2 needle here/);
  assert.match(text(await search.execute("2", { filename: "ro" })), /src\/ro\.txt/);
  assert.equal(text(await search.execute("3", { filename: "loose" })), "No matches.");
  assert.match(text(await read.execute("4", { path: path.join(root, "src/a.txt") })), /needle here/);
});

test("edit an existing file and create a new one", async t => {
  const root = fixture(t);
  const tools = workspace(root, ["src"], ["src/a.txt", "src/new.txt"]);
  const read = pick(tools, "read"), edit = pick(tools, "edit"), write = pick(tools, "write");
  const a = path.join(root, "src/a.txt"), fresh = path.join(root, "src/new.txt");
  await read.execute("1", { path: a });
  await edit.execute("2", { path: a, edits: [{ oldText: "alpha", newText: "beta" }] });
  assert.match(fs.readFileSync(a, "utf8"), /^beta\nneedle here/);
  await write.execute("3", { path: fresh, content: "fresh\n" });
  assert.equal(fs.readFileSync(fresh, "utf8"), "fresh\n");
});

test("denies read-only files and paths outside scope", async t => {
  const root = fixture(t);
  const tools = workspace(root, ["src"], ["src/a.txt"]);
  const write = pick(tools, "write"), read = pick(tools, "read");
  await denied(write.execute("1", { path: path.join(root, "src/ro.txt"), content: "x" }));
  await denied(write.execute("2", { path: path.join(root, "loose.txt"), content: "x" }));
  await denied(read.execute("3", { path: path.join(root, "..", "escape.txt") }));
  assert.equal(fs.readFileSync(path.join(root, "src/ro.txt"), "utf8"), "read only\n");
});

test("rejects symlinked paths", async t => {
  const root = fixture(t), outside = fixture(t);
  try { dirLink(outside, path.join(root, "link")); } catch { return t.skip("directory links unsupported"); }
  const read = pick(workspace(root, ["src"], ["src/a.txt"]), "read");
  await denied(read.execute("1", { path: path.join(root, "link/loose.txt") }));
});

test("denies writing through a parent swapped for a link after the scope was built", async t => {
  const root = fixture(t), outside = fixture(t);
  const tools = workspace(root, ["src"], ["src/a.txt"]);
  const read = pick(tools, "read"), write = pick(tools, "write");
  const target = path.join(root, "src/a.txt"), external = path.join(outside, "src/a.txt");
  // Read while "src" is still a real directory, so only the link check can deny.
  await read.execute("1", { path: target });
  fs.renameSync(path.join(root, "src"), path.join(root, "src-original"));
  try { dirLink(path.join(outside, "src"), path.join(root, "src")); } catch { return t.skip("directory links unsupported"); }
  await denied(write.execute("2", { path: target, content: "clobbered\n" }));
  assert.equal(fs.readFileSync(external, "utf8"), "alpha\nneedle here\n");
});

test("check reports success and failure", async t => {
  const root = fixture(t);
  const pass = await checkTool(root, [process.execPath, "-e", "console.log('all good')"]).execute();
  assert.equal(pass.isError, false);
  assert.match(text(pass), /Exit 0[\s\S]*all good/);
  const fail = await checkTool(root, [process.execPath, "-e", "console.error('boom'); process.exit(3)"]).execute();
  assert.equal(fail.isError, true);
  assert.match(text(fail), /Exit 3[\s\S]*boom/);
});
