const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');

const root = path.resolve(__dirname, '..');
const buildDir = process.env.VM_BUILD_DIR || path.join(root, '..', 'build');
const executable = process.env.VM_SIM_EXECUTABLE
  ? path.resolve(process.env.VM_SIM_EXECUTABLE)
  : path.join(buildDir, process.platform === 'win32' ? 'vm_sim.exe' : 'vm_sim');
assert.ok(fs.existsSync(executable), `Build the simulator first: ${executable}`);
const tempDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vm-sim-test-'));

function run(args) {
  return spawnSync(executable, args, { cwd: root, encoding: 'utf8' });
}

try {
  const helpAfterOptions = run(['--algorithm', 'fifo', '--help']);
  assert.equal(helpAfterOptions.status, 0, helpAfterOptions.stderr);
  assert.match(helpAfterOptions.stdout, /Usage:/);

  const table = run(['--algorithm', 'all', '--frames', '3', '--generate', '12', '--pattern', 'sequential', '--pages', '6']);
  assert.equal(table.status, 0, table.stderr);
  assert.match(table.stdout, /Workload:/);
  assert.match(table.stdout, /optimal\s+3\s+12/);

  const csv = run(['--algorithm', 'all', '--frames', '3', '--generate', '12', '--pattern', 'sequential', '--pages', '6', '--csv', '-']);
  assert.equal(csv.status, 0, csv.stderr);
  const lines = csv.stdout.trim().split(/\r?\n/);
  assert.equal(lines.length, 5, 'Expected one header and four algorithm rows');
  assert.match(lines[0], /elapsed_ms$/);
  assert.ok(lines.slice(1).every(line => line.split(',').length === 10));

  const timeline = run(['--algorithm', 'clock', '--frames', '3', '--generate', '12', '--pattern', 'sequential', '--pages', '6', '--timeline']);
  assert.equal(timeline.status, 0, timeline.stderr);
  assert.match(timeline.stdout, /Timeline/);
  assert.match(timeline.stdout, /victim=/);

  const zeroFrames = run(['--algorithm', 'fifo', '--frames', '0', '--generate', '12', '--pattern', 'sequential', '--pages', '6']);
  assert.notEqual(zeroFrames.status, 0);

  const negativeTrace = path.join(tempDir, 'negative.txt');
  fs.writeFileSync(negativeTrace, '1 -2 3\n', 'utf8');
  const invalidTrace = run(['--algorithm', 'fifo', '--frames', '3', '--trace', negativeTrace]);
  assert.notEqual(invalidTrace.status, 0);
  assert.match(invalidTrace.stderr, /negative page number/);

  console.log('All CLI integration tests passed.');
} finally {
  fs.rmSync(tempDir, { recursive: true, force: true });
}
