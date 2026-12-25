const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const outputRoot = process.env.VM_SIM_OUTPUT_DIR || path.join(require('node:os').tmpdir(), 'virtual-memory-simulation');
const csvPath = process.env.BENCHMARK_CSV || path.join(outputRoot, 'results', 'benchmark.csv');
assert.ok(fs.existsSync(csvPath), 'Run scripts/run_benchmarks.js first.');
const lines = fs.readFileSync(csvPath, 'utf8').trim().split(/\r?\n/);
const headers = lines.shift().split(',');
assert.equal(headers.join(','), 'workload,algorithm,frames,accesses,hits,faults,evictions,hit_ratio,fault_rate,elapsed_ms');
const rows = lines.map(line => Object.fromEntries(line.split(',').map((value, index) => [headers[index], value])));
assert.equal(rows.length, 96, 'Expected 3 workloads × 4 policies × 8 frame counts.');

const keys = new Set();
for (const row of rows) {
  const accesses = Number(row.accesses), hits = Number(row.hits), faults = Number(row.faults);
  const frames = Number(row.frames), evictions = Number(row.evictions);
  assert.equal(hits + faults, accesses, `${row.workload}/${row.algorithm}/${frames}: hits + faults`);
  assert.equal(evictions, Math.max(0, faults - frames), `${row.workload}/${row.algorithm}/${frames}: eviction count`);
  assert.ok(Number.isFinite(Number(row.elapsed_ms)) && Number(row.elapsed_ms) >= 0);
  const key = `${row.workload}|${row.algorithm}|${frames}`;
  assert.ok(!keys.has(key), `Duplicate benchmark row: ${key}`);
  keys.add(key);
}

for (const workload of ['sequential_2000.txt', 'random_2000.txt', 'locality_2000.txt']) {
  for (const frames of [2, 3, 4, 6, 8, 12, 16, 32]) {
    const cell = rows.filter(row => row.workload === workload && Number(row.frames) === frames);
    const optimal = Number(cell.find(row => row.algorithm === 'optimal').faults);
    assert.ok(cell.every(row => optimal <= Number(row.faults)), `${workload} at ${frames} frames: Optimal must not exceed a policy's faults`);
  }
}

const localityEight = rows.filter(row => row.workload === 'locality_2000.txt' && Number(row.frames) === 8);
const expectedFaults = { fifo: 597, lru: 423, optimal: 224, clock: 515 };
for (const [algorithm, faults] of Object.entries(expectedFaults)) {
  assert.equal(Number(localityEight.find(row => row.algorithm === algorithm).faults), faults);
}

for (const name of ['faults_sequential_2000.svg', 'faults_random_2000.svg', 'faults_locality_2000.svg', 'hit_ratio_locality_8_frames.svg']) {
  const file = path.join(process.env.CHART_OUTPUT_DIR || path.join(outputRoot, 'charts'), name);
  assert.ok(fs.existsSync(file), `Missing chart: ${name}`);
  const svg = fs.readFileSync(file, 'utf8');
  assert.match(svg, /^<svg\s/);
  assert.doesNotMatch(svg, /NaN|undefined/);
}
console.log('Benchmark outputs validated: 96 rows, invariants, Optimal baseline, and 4 SVG charts.');
