const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const outputRoot = process.env.VM_SIM_OUTPUT_DIR || path.join(require('os').tmpdir(), 'virtual-memory-simulation');
const buildDir = process.env.VM_BUILD_DIR || path.join(root, '..', 'build');
const executable = process.env.VM_SIM_EXECUTABLE
  ? path.resolve(process.env.VM_SIM_EXECUTABLE)
  : path.join(buildDir, process.platform === 'win32' ? 'vm_sim.exe' : 'vm_sim');
const traceDir = path.join(outputRoot, 'traces');
const resultDir = path.join(outputRoot, 'results');
const outputPath = path.join(resultDir, 'benchmark.csv');
const frames = '2,3,4,6,8,12,16,32';
const length = 2000;
const pageCount = 32;
const seed = 2026;
const patterns = ['sequential', 'random', 'locality'];
const header = 'workload,algorithm,frames,accesses,hits,faults,evictions,hit_ratio,fault_rate,elapsed_ms';

if (!fs.existsSync(executable)) {
  console.error(`Simulator not found: ${executable}`);
  console.error('Build it first with build_windows.bat or make.');
  process.exit(1);
}
fs.mkdirSync(traceDir, { recursive: true });
fs.mkdirSync(resultDir, { recursive: true });
const rows = [];

for (const pattern of patterns) {
  const traceName = `${pattern}_${length}.txt`;
  const tracePath = path.join(traceDir, traceName);
  const generate = spawnSync(executable, [
    '--algorithm', 'fifo', '--frames', '2', '--generate', String(length),
    '--pattern', pattern, '--pages', String(pageCount), '--seed', String(seed),
    '--write-trace', tracePath, '--csv', '-'
  ], { cwd: root, encoding: 'utf8' });
  if (generate.error || generate.status !== 0) {
    console.error(generate.error || generate.stderr || `Trace generation failed for ${pattern}`);
    process.exit(1);
  }

  const benchmark = spawnSync(executable, [
    '--algorithm', 'all', '--frames', frames, '--trace', tracePath, '--csv', '-'
  ], { cwd: root, encoding: 'utf8', maxBuffer: 8 * 1024 * 1024 });
  if (benchmark.error || benchmark.status !== 0) {
    console.error(benchmark.error || benchmark.stderr || `Benchmark failed for ${pattern}`);
    process.exit(1);
  }
  const lines = benchmark.stdout.trim().split(/\r?\n/);
  rows.push(...lines.slice(1).filter(Boolean));
  console.log(`${traceName}: ${lines.length - 1} result rows`);
}

fs.writeFileSync(outputPath, `${header}\n${rows.join('\n')}\n`, 'utf8');
console.log(`Wrote ${rows.length} benchmark rows to ${outputPath}`);
