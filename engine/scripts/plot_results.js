const fs = require('fs');
const path = require('path');

const outputRoot = process.env.VM_SIM_OUTPUT_DIR || path.join(require('os').tmpdir(), 'virtual-memory-simulation');
const inputPath = process.env.BENCHMARK_CSV || path.join(outputRoot, 'results', 'benchmark.csv');
const outputDir = process.env.CHART_OUTPUT_DIR || path.join(outputRoot, 'charts');
const colors = { fifo: '#E07A5F', lru: '#3D85C6', optimal: '#2A9D8F', clock: '#8E6CBA' };
const order = ['fifo', 'lru', 'optimal', 'clock'];
const esc = value => String(value).replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');

function parseCsv(text) {
  const lines = text.trim().split(/\r?\n/);
  const headers = lines.shift().split(',');
  return lines.map(line => {
    const columns = line.split(',');
    return Object.fromEntries(headers.map((header, i) => [header, columns[i]]));
  });
}

function chartSvg(title, xTitle, yTitle, categories, series, valueKey, percent = false) {
  const width = 1040, height = 600;
  const left = 92, right = 54, top = 86, bottom = 104;
  const plotW = width - left - right, plotH = height - top - bottom;
  const maxRaw = Math.max(1, ...series.flatMap(s => s.values));
  const maxValue = percent ? 1 : Math.ceil(maxRaw / 100) * 100 || 1;
  const grid = [];
  const yLabels = [];
  for (let step = 0; step <= 5; step++) {
    const value = maxValue * step / 5;
    const y = top + plotH - (value / maxValue) * plotH;
    grid.push(`<line x1="${left}" y1="${y}" x2="${left + plotW}" y2="${y}" stroke="#E2E8F0" stroke-width="1"/>`);
    yLabels.push(`<text x="${left - 14}" y="${y + 5}" text-anchor="end" class="tick">${percent ? `${Math.round(value * 100)}%` : Math.round(value)}</text>`);
  }
  const x = index => categories.length === 1 ? left + plotW / 2 : left + index * plotW / (categories.length - 1);
  const y = value => top + plotH - (value / maxValue) * plotH;
  const xLabels = categories.map((category, i) => `<text x="${x(i)}" y="${top + plotH + 28}" text-anchor="middle" class="tick">${esc(category)}</text>`);
  const seriesMarkup = series.map(s => {
    const points = s.values.map((value, i) => `${x(i)},${y(value)}`).join(' ');
    const circles = s.values.map((value, i) => `<circle cx="${x(i)}" cy="${y(value)}" r="5" fill="${colors[s.name]}"/>`).join('');
    return `<polyline points="${points}" fill="none" stroke="${colors[s.name]}" stroke-width="3" stroke-linejoin="round" stroke-linecap="round"/>${circles}`;
  }).join('');
  const legend = series.map((s, i) => {
    const lx = left + i * 195;
    return `<line x1="${lx}" y1="${height - 34}" x2="${lx + 26}" y2="${height - 34}" stroke="${colors[s.name]}" stroke-width="4"/><text x="${lx + 36}" y="${height - 29}" class="legend">${s.name.toUpperCase()}</text>`;
  }).join('');
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${width}" height="${height}" viewBox="0 0 ${width} ${height}">
<style>text{font-family:Inter,Arial,sans-serif;fill:#172033}.title{font-size:28px;font-weight:700}.subtitle{font-size:15px;fill:#64748B}.tick{font-size:13px;fill:#64748B}.axis{font-size:15px;font-weight:600}.legend{font-size:13px;font-weight:700}</style>
<rect width="100%" height="100%" fill="#FFFFFF"/><text x="${left}" y="42" class="title">${esc(title)}</text><text x="${left}" y="66" class="subtitle">Deterministic simulator results; lower fault count is better.</text>
${grid.join('')}${yLabels.join('')}<line x1="${left}" y1="${top + plotH}" x2="${left + plotW}" y2="${top + plotH}" stroke="#64748B"/><line x1="${left}" y1="${top}" x2="${left}" y2="${top + plotH}" stroke="#64748B"/>
${xLabels.join('')}${seriesMarkup}<text x="${left + plotW / 2}" y="${height - 65}" text-anchor="middle" class="axis">${esc(xTitle)}</text><text x="26" y="${top + plotH / 2}" text-anchor="middle" class="axis" transform="rotate(-90 26 ${top + plotH / 2})">${esc(yTitle)}</text>${legend}</svg>`;
}

function barSvg(title, names, values) {
  const width = 1040, height = 600;
  const left = 100, right = 64, top = 96, bottom = 92;
  const plotW = width - left - right, plotH = height - top - bottom;
  const grid = [], labels = [];
  for (let step = 0; step <= 5; step++) {
    const ratio = step / 5;
    const y = top + plotH - ratio * plotH;
    grid.push(`<line x1="${left}" y1="${y}" x2="${left + plotW}" y2="${y}" stroke="#E2E8F0"/>`);
    labels.push(`<text x="${left - 14}" y="${y + 5}" text-anchor="end" class="tick">${Math.round(ratio * 100)}%</text>`);
  }
  const groupW = plotW / names.length;
  const bars = names.map((name, i) => {
    const value = values[i];
    const barW = groupW * 0.48;
    const x = left + i * groupW + (groupW - barW) / 2;
    const h = value * plotH;
    const y = top + plotH - h;
    return `<rect x="${x}" y="${y}" width="${barW}" height="${h}" rx="7" fill="${colors[name]}"/><text x="${x + barW / 2}" y="${y - 12}" text-anchor="middle" class="tick">${(value * 100).toFixed(1)}%</text><text x="${x + barW / 2}" y="${top + plotH + 28}" text-anchor="middle" class="legend">${name.toUpperCase()}</text>`;
  }).join('');
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${width}" height="${height}" viewBox="0 0 ${width} ${height}"><style>text{font-family:Inter,Arial,sans-serif;fill:#172033}.title{font-size:28px;font-weight:700}.subtitle{font-size:15px;fill:#64748B}.tick{font-size:14px;fill:#64748B}.legend{font-size:14px;font-weight:700}.axis{font-size:15px;font-weight:600}</style><rect width="100%" height="100%" fill="#FFFFFF"/><text x="${left}" y="42" class="title">${esc(title)}</text><text x="${left}" y="66" class="subtitle">Higher hit ratio means fewer simulated page faults for this trace.</text>${grid.join('')}${labels.join('')}<line x1="${left}" y1="${top + plotH}" x2="${left + plotW}" y2="${top + plotH}" stroke="#64748B"/><line x1="${left}" y1="${top}" x2="${left}" y2="${top + plotH}" stroke="#64748B"/>${bars}<text x="${left + plotW / 2}" y="${height - 28}" text-anchor="middle" class="axis">Algorithm</text></svg>`;
}

if (!fs.existsSync(inputPath)) {
  console.error(`Missing benchmark file: ${inputPath}`);
  process.exit(1);
}
fs.mkdirSync(outputDir, { recursive: true });
const rows = parseCsv(fs.readFileSync(inputPath, 'utf8'));
const workloads = [...new Set(rows.map(row => row.workload))];
for (const workload of workloads) {
  const subset = rows.filter(row => row.workload === workload);
  const frameCounts = [...new Set(subset.map(row => Number(row.frames)))].sort((a, b) => a - b);
  const series = order.map(name => ({
    name,
    values: frameCounts.map(frame => {
      const row = subset.find(item => item.algorithm === name && Number(item.frames) === frame);
      return Number(row.faults);
    })
  }));
  const title = `${workload.replace(/\.txt$/i, '')}: page faults vs. frame count`;
  const svg = chartSvg(title, 'Number of page frames', 'Page faults', frameCounts, series, 'faults');
  const filename = workload.replace(/\.txt$/i, '').replace(/[^a-zA-Z0-9_-]/g, '_');
  fs.writeFileSync(path.join(outputDir, `faults_${filename}.svg`), svg, 'utf8');
}

const chosenFrames = 8;
const locality = rows.filter(row => row.workload === 'locality_2000.txt' && Number(row.frames) === chosenFrames);
if (locality.length === order.length) {
  const values = order.map(name => Number(locality.find(row => row.algorithm === name).hit_ratio));
  const svg = barSvg(`Hit ratio at ${chosenFrames} frames (locality trace)`, order, values);
  fs.writeFileSync(path.join(outputDir, `hit_ratio_locality_${chosenFrames}_frames.svg`), svg, 'utf8');
}
console.log(`Wrote ${workloads.length + (locality.length === order.length ? 1 : 0)} SVG charts to ${outputDir}`);
