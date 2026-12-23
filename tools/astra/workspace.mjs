import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { createReadTool, createEditTool, createWriteTool } from "@earendil-works/pi-coding-agent";

const privateName = /^(?:\.|node_modules$|build$|cmake-build-|bin$|local$|runtime$|credentials|secrets?|auth\.json$)|\.(?:pem|pfx|key|log|dmp|exe|dll|db|sqlite|pcap|sav)$/i;
const result = text => ({ content: [{ type: "text", text }] });

// Resolve each filesystem operation against the original scope. Never follow a
// redirected parent, including junctions in otherwise readable source trees.
export function workspace(root, reads, writes) {
  function local(file) {
    const name = path.relative(root, path.resolve(root, file));
    const parts = name.split(path.sep);
    if (!name || path.isAbsolute(name) || parts.some(p => privateName.test(p) || /[:. ]$|:/.test(p)))
      throw new Error("Choose a project source file within the assigned scope.");
    let current = root;
    for (const part of parts) {
      current = path.join(current, part);
      const stat = fs.lstatSync(current, { throwIfNoEntry: false });
      if (stat?.isSymbolicLink() || (stat?.isFile() && stat.nlink > 1))
        throw new Error("Linked paths are outside the worker scope.");
    }
    return name.split(path.sep).join("/");
  }

  const editable = new Set(writes.map(local));
  const readable = new Set(editable);
  for (const name of editable) {
    if (fs.existsSync(path.join(root, name)) && !fs.statSync(path.join(root, name)).isFile()) throw new Error("--write needs an exact file.");
  }
  function include(name) {
    const stat = fs.lstatSync(path.join(root, name));
    if (stat.isFile() && stat.nlink === 1) readable.add(name);
    if (!stat.isDirectory()) return;
    for (const item of fs.readdirSync(path.join(root, name), { withFileTypes: true })) {
      if (!item.isSymbolicLink() && !privateName.test(item.name))
        include(name + "/" + item.name);
    }
  }
  for (const file of reads) include(local(file));

  const seen = new Map();
  function load(file) {
    const name = local(file);
    if (!readable.has(name)) throw new Error("Outside the assigned files.");
    const stat = fs.statSync(file);
    if (!stat.isFile() || stat.size > 8 * 1024 * 1024) throw new Error("Expected source text up to 8 MiB.");
    const data = fs.readFileSync(file);
    if (data.includes(0)) throw new Error("Binary file skipped.");
    return data;
  }
  const ops = {
    access: async file => {
      if (!readable.has(local(file))) throw new Error("Outside the assigned files.");
      fs.accessSync(file);
    },
    readFile: async file => {
      const data = load(file);
      if (editable.has(local(file))) seen.set(file, data);
      return data;
    },
    // Directory creation happens only after validating the exact destination.
    mkdir: async () => {},
    writeFile: async (file, content) => {
      if (!editable.has(local(file))) throw new Error("Read-only file.");
      if (fs.existsSync(file)) {
        if (!seen.get(file)?.equals(load(file))) throw new Error("Read the current file before overwriting it.");
        fs.writeFileSync(file, content);
      } else {
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, content, { flag: "wx" });
      }
      seen.set(file, Buffer.from(content));
    },
  };
  const search = {
    name: "search", label: "Search",
    description: "List scoped files by filename substring or find literal text with line numbers. First 60 matches.",
    parameters: { type: "object", properties: { filename: { type: "string" }, text: { type: "string" } } },
    async execute(id, { filename = "", text = "" }) {
      const hits = [];
      for (const name of readable) {
        if (!name.toLowerCase().includes(filename.toLowerCase())) continue;
        if (!text) hits.push(name);
        else {
          let lines;
          try { lines = load(path.join(root, name)).toString().split(/\r?\n/); }
          catch { continue; }
          for (let i = 0; i < lines.length && hits.length < 60; i++) {
            if (lines[i].includes(text)) hits.push(name + ":" + (i + 1) + " " + lines[i].slice(0, 240));
          }
        }
        if (hits.length >= 60) break;
      }
      return result(hits.join("\n") || "No matches.");
    },
  };
  const tools = [search, createReadTool(root, { operations: ops })];
  if (editable.size) tools.push(createEditTool(root, { operations: ops }), createWriteTool(root, { operations: ops }));
  return tools;
}

export function checkTool(root, argv) {
  return {
    name: "check", label: "Run check",
    description: "Run the check assigned by Astra. No arguments.",
    parameters: { type: "object", properties: {}, additionalProperties: false },
    async execute() {
      const run = spawnSync(argv[0], argv.slice(1), {
        cwd: root, encoding: "utf8", windowsHide: true, timeout: 300000,
        maxBuffer: 8 * 1024 * 1024, stdio: ["ignore", "pipe", "pipe"],
      });
      if (run.error) throw run.error;
      const output = (run.stdout + "\n" + run.stderr).trim();
      const clipped = output.length <= 6000 ? output : output.slice(0, 3000) + "\n...\n" + output.slice(-3000);
      return { ...result("Exit " + run.status + "\n" + clipped), isError: run.status !== 0 };
    },
  };
}
