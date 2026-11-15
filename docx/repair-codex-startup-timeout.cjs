'use strict';
//
// Codex (openai.chatgpt) VS Code extension: extend the sidebar webview startup
// watchdog from 30 s to 120 s.
//
// Why: on this Windows 7 + VxKex machine the webview sometimes needs more than
// 30 s to report "renderer_ready" (cold start, busy extension host, low free
// memory). The stock watchdog then REPLACES the loading page with the static
// "Codex could not start" page, so waiting longer does not help. Every
// extension upgrade overwrites out/extension.js and brings the 30 s back.
//
// What it changes: one place in out/extension.js, inside the watchdog class:
//     ...timeoutMs:3e4})},3e4)   ->   ...timeoutMs:12e4})},12e4)
// The extension still has to receive "renderer_ready"; nothing is faked and the
// watchdog is not disabled.
//
// Usage (use the portable Node, not VS Code's):
//   node repair-codex-startup-timeout.cjs --check      report state only, change nothing
//   node repair-codex-startup-timeout.cjs --apply      back up, patch, verify
//   node repair-codex-startup-timeout.cjs --rollback   restore the original of the current version
// Optional: --ext-dir <full path of the openai.chatgpt-* directory>
//
// Exit codes: 0 = patched / already patched / rolled back / (check) patched
//             1 = error
//             2 = (check) not patched, the known 30 s watchdog is present
//             3 = watchdog code not recognised - review the new version by hand
//
// After --apply or --rollback run "Developer: Reload Window" in VS Code.
//
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');

const DATA_DIR = 'D:\\VSCode-win32-x64-1.107.1\\data';
const EXT_ROOT = path.join(DATA_DIR, 'extensions');
const BACKUP_ROOT = path.join(DATA_DIR, 'codex-startup-timeout-backups');

const ORIGINAL = 'receivedWebviewMessage:this.receivedWebviewMessage,timeoutMs:3e4})},3e4)';
const PATCHED = 'receivedWebviewMessage:this.receivedWebviewMessage,timeoutMs:12e4})},12e4)';
// Any watchdog of the same shape, whatever the number is.
const SHAPE = /receivedWebviewMessage:this\.receivedWebviewMessage,timeoutMs:([0-9.e]+)\}\)\},([0-9.e]+)\)/g;

const sha256 = buf => crypto.createHash('sha256').update(buf).digest('hex').toUpperCase();
const count = (text, needle) => text.split(needle).length - 1;

function argValue(name) {
  const i = process.argv.indexOf(name);
  return i > 0 && i + 1 < process.argv.length ? process.argv[i + 1] : null;
}

function findExtensionDir() {
  const explicit = argValue('--ext-dir');
  if (explicit) return explicit;

  // Prefer what VS Code has registered as installed.
  try {
    const list = JSON.parse(fs.readFileSync(path.join(EXT_ROOT, 'extensions.json'), 'utf8'));
    const hit = list.find(e => e && e.identifier && String(e.identifier.id).toLowerCase() === 'openai.chatgpt');
    if (hit && hit.relativeLocation) {
      const dir = path.join(EXT_ROOT, hit.relativeLocation);
      if (fs.existsSync(dir)) return dir;
    }
  } catch (e) { /* fall through to directory scan */ }

  const dirs = fs.readdirSync(EXT_ROOT)
    .filter(n => /^openai\.chatgpt-/i.test(n))
    .map(n => path.join(EXT_ROOT, n))
    .filter(p => fs.statSync(p).isDirectory())
    .sort((a, b) => fs.statSync(b).mtimeMs - fs.statSync(a).mtimeMs);
  if (dirs.length === 0) throw new Error('No openai.chatgpt-* directory under ' + EXT_ROOT);
  return dirs[0];
}

function inspect(text) {
  const shapes = [];
  let m;
  SHAPE.lastIndex = 0;
  while ((m = SHAPE.exec(text)) !== null) shapes.push({ logged: m[1], timer: m[2] });
  const original = count(text, ORIGINAL);
  const patched = count(text, PATCHED);
  let state;
  if (patched === 1 && original === 0) state = 'patched';
  else if (original === 1 && patched === 0) state = 'original';
  else state = 'unknown';
  return { state, original, patched, shapes };
}

function main() {
  const mode = process.argv.includes('--apply') ? 'apply'
    : process.argv.includes('--rollback') ? 'rollback'
    : 'check';

  const extDir = findExtensionDir();
  const target = path.join(extDir, 'out', 'extension.js');
  const version = path.basename(extDir);
  const backupDir = path.join(BACKUP_ROOT, version);
  const backupFile = path.join(backupDir, 'extension.js.original');
  const reportFile = path.join(backupDir, 'report.json');

  const bytes = fs.readFileSync(target);
  const text = bytes.toString('utf8');
  const info = inspect(text);

  console.log('Extension : ' + version);
  console.log('File      : ' + target);
  console.log('SHA256    : ' + sha256(bytes));
  console.log('State     : ' + info.state +
    '  (30s anchor x' + info.original + ', 120s anchor x' + info.patched + ')');
  console.log('Watchdogs : ' + (info.shapes.length
    ? info.shapes.map(s => 'timeoutMs=' + s.logged + ' / setTimeout=' + s.timer).join('; ')
    : 'none found'));

  if (mode === 'check') {
    if (info.state === 'patched') { console.log('RESULT: already patched (120 s).'); return 0; }
    if (info.state === 'original') { console.log('RESULT: NOT patched, stock 30 s watchdog present. Run with --apply.'); return 2; }
    console.log('RESULT: watchdog code not recognised. Do not patch blindly; review this version.');
    return 3;
  }

  if (mode === 'rollback') {
    if (!fs.existsSync(reportFile) || !fs.existsSync(backupFile)) throw new Error('No backup/report for ' + version);
    const report = JSON.parse(fs.readFileSync(reportFile, 'utf8'));
    if (sha256(bytes) !== report.afterHash) throw new Error('Current file is not the patched file recorded in the report; refusing to overwrite.');
    const orig = fs.readFileSync(backupFile);
    if (sha256(orig) !== report.beforeHash) throw new Error('Backup hash mismatch; refusing to restore.');
    fs.writeFileSync(target, orig);
    if (sha256(fs.readFileSync(target)) !== report.beforeHash) throw new Error('Post-restore hash mismatch.');
    report.rolledBack = new Date().toISOString();
    fs.writeFileSync(reportFile, JSON.stringify(report, null, 2));
    console.log('RESULT: restored the original file. Reload the VS Code window.');
    return 0;
  }

  // apply
  if (info.state === 'patched') { console.log('RESULT: already patched (120 s). Nothing to do.'); return 0; }
  if (info.state !== 'original') {
    console.log('RESULT: watchdog code not recognised. Nothing was changed.');
    return 3;
  }

  fs.mkdirSync(backupDir, { recursive: true });
  if (fs.existsSync(backupFile)) {
    if (sha256(fs.readFileSync(backupFile)) !== sha256(bytes)) throw new Error('An existing backup differs from the current original: ' + backupFile);
  } else {
    fs.writeFileSync(backupFile, bytes, { flag: 'wx' });
  }

  const candidateText = text.replace(ORIGINAL, PATCHED);
  const candidateBytes = Buffer.from(candidateText, 'utf8');
  if (candidateBytes.length !== bytes.length + 2) throw new Error('Unexpected size change: ' + (candidateBytes.length - bytes.length));
  // Must end in .js: "node --check" rejects unknown file extensions.
  const candidateFile = path.join(backupDir, 'extension.candidate.js');
  fs.writeFileSync(candidateFile, candidateBytes);

  const checked = spawnSync(process.execPath, ['--check', candidateFile], {
    env: Object.assign({}, process.env, { ELECTRON_RUN_AS_NODE: '1' }),
    windowsHide: true, timeout: 120000, encoding: 'utf8'
  });
  if (checked.status !== 0) throw new Error('Syntax check failed (exit ' + checked.status + '): ' + (checked.stderr || checked.error));

  if (sha256(fs.readFileSync(target)) !== sha256(bytes)) throw new Error('Target changed while preparing; nothing was written.');
  fs.writeFileSync(target, candidateBytes);
  const after = fs.readFileSync(target);
  if (sha256(after) !== sha256(candidateBytes)) throw new Error('Post-write hash mismatch.');
  if (inspect(after.toString('utf8')).state !== 'patched') throw new Error('Post-write state check failed.');

  fs.writeFileSync(reportFile, JSON.stringify({
    time: new Date().toISOString(),
    version: version,
    file: target,
    backup: backupFile,
    beforeHash: sha256(bytes),
    afterHash: sha256(candidateBytes),
    syntaxCheckExit: checked.status,
    change: '30 s -> 120 s (timeoutMs log field and setTimeout delay)'
  }, null, 2));

  console.log('Backup    : ' + backupFile);
  console.log('New SHA256: ' + sha256(candidateBytes));
  console.log('RESULT: patched to 120 s. Run "Developer: Reload Window" in VS Code.');
  return 0;
}

try {
  process.exitCode = main();
} catch (error) {
  console.log('ERROR: ' + error.message);
  process.exitCode = 1;
}
