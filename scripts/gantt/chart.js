const fileInput = document.querySelector('#file-input');
const folderInput = document.querySelector('#folder-input');
const chartRoot = document.querySelector('#chart');
const emptyState = document.querySelector('#empty-state');
const tooltip = document.querySelector('#tooltip');
const jobCount = document.querySelector('#job-count');
const makespan = document.querySelector('#makespan');
const selectedJob = document.querySelector('#selected-job');
const instanceName = document.querySelector('#instance-name');
const sourceName = document.querySelector('#source-name');
const resultSelect = document.querySelector('#result-select');
const prevButton = document.querySelector('#prev-button');
const nextButton = document.querySelector('#next-button');
const filterInput = document.querySelector('#filter-input');
const listCount = document.querySelector('#list-count');
const statusLine = document.querySelector('#status');
const fitToggle = document.querySelector('#fit-toggle');
let currentRender = null;
let loadedResults = [];
let visibleResults = [];

function setStatus(message, isError = false) {
  statusLine.textContent = message;
  statusLine.classList.toggle('error', isError);
}

function isGanttResult(data) {
  return data && Array.isArray(data.jobs) && data.jobs.length > 0 &&
    Number.isFinite(Number(data.makespan));
}

// Le os arquivos um a um: um arquivo invalido nao derruba os demais.
async function loadFiles(fileList) {
  if (typeof d3 === 'undefined') {
    setStatus('D3 did not load (the page needs internet access to cdn.jsdelivr.net).', true);
    return;
  }
  const files = [...fileList];
  const jsonFiles = files.filter(file => file.name.toLowerCase().endsWith('.json'));
  const skipped = [];
  const results = [];
  for (const file of jsonFiles) {
    try {
      const data = JSON.parse(await file.text());
      if (isGanttResult(data)) {
        results.push({ name: file.name, data });
      } else {
        skipped.push(`${file.name} (not a Gantt result)`);
      }
    } catch (error) {
      skipped.push(`${file.name} (invalid JSON)`);
    }
  }
  results.sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true }));
  loadedResults = results;
  filterInput.value = '';
  refreshList(0);

  const ignoredOther = files.length - jsonFiles.length;
  const parts = [`${results.length} of ${files.length} files loaded`];
  if (ignoredOther) parts.push(`${ignoredOther} non-JSON ignored`);
  if (skipped.length) parts.push(`${skipped.length} skipped: ${skipped.slice(0, 3).join(', ')}${skipped.length > 3 ? ', ...' : ''}`);
  setStatus(parts.join(' · '), results.length === 0);
  if (!results.length) {
    emptyState.hidden = false;
    chartRoot.replaceChildren();
  }
}

function refreshList(selectIndex) {
  const query = filterInput.value.trim().toLowerCase();
  visibleResults = loadedResults.filter(result => result.name.toLowerCase().includes(query));
  resultSelect.replaceChildren();
  visibleResults.forEach((result, index) => resultSelect.add(new Option(result.name, index)));
  const hasResults = visibleResults.length > 0;
  resultSelect.disabled = !hasResults;
  filterInput.disabled = loadedResults.length === 0;
  listCount.textContent = loadedResults.length ? `${visibleResults.length}/${loadedResults.length}` : '';
  if (hasResults) {
    resultSelect.value = String(Math.min(selectIndex, visibleResults.length - 1));
    showSelected();
  }
  updateNavigation();
}

function showSelected() {
  const result = visibleResults[Number(resultSelect.value)];
  if (result) render(result.data, result.name);
  updateNavigation();
}

function updateNavigation() {
  const index = Number(resultSelect.value);
  prevButton.disabled = !visibleResults.length || index <= 0;
  nextButton.disabled = !visibleResults.length || index >= visibleResults.length - 1;
}

function step(delta) {
  const next = Number(resultSelect.value) + delta;
  if (next >= 0 && next < visibleResults.length) {
    resultSelect.value = String(next);
    showSelected();
  }
}

// Depois de ler, limpa o input: escolher a mesma pasta/arquivos de novo
// (apos regerar os JSONs) volta a disparar o evento "change".
function onInputChange(event) {
  const files = [...event.target.files];
  event.target.value = '';
  loadFiles(files);
}
fileInput.addEventListener('change', onInputChange);
folderInput.addEventListener('change', onInputChange);

resultSelect.addEventListener('change', showSelected);
prevButton.addEventListener('click', () => step(-1));
nextButton.addEventListener('click', () => step(1));
filterInput.addEventListener('input', () => refreshList(0));
fitToggle.addEventListener('change', () => { if (currentRender) render(currentRender.data, currentRender.name); });
document.addEventListener('keydown', event => {
  if (event.target === filterInput) return;
  if (event.key === 'ArrowLeft') step(-1);
  if (event.key === 'ArrowRight') step(1);
});

// Arrastar e soltar arquivos .json na pagina (pastas: use "Open result folder").
window.addEventListener('dragover', event => event.preventDefault());
window.addEventListener('drop', event => {
  event.preventDefault();
  loadFiles(event.dataTransfer.files);
});

if (typeof d3 === 'undefined') {
  setStatus('D3 did not load (the page needs internet access to cdn.jsdelivr.net).', true);
}

function render(data, name = '') {
  const jobs = data.jobs || [];
  if (!jobs.length) return;
  currentRender = { data, name };
  chartRoot.replaceChildren();
  emptyState.hidden = true;
  instanceName.textContent = data.instance || name.replace(/\.json$/i, '');
  sourceName.textContent = data.source || '-';
  jobCount.textContent = jobs.length;
  makespan.textContent = data.makespan;
  selectedJob.textContent = '-';

  const margin = { top: 24, right: 28, bottom: 48, left: 62 };
  // "Fit to window": a programacao inteira cabe na largura do painel (use o zoom
  // para detalhar). Desligado: 72 px por job, com rolagem horizontal.
  const panelWidth = chartRoot.parentElement.clientWidth - 40;
  const width = fitToggle.checked
    ? Math.max(700, panelWidth)
    : Math.max(900, jobs.length * 72 + margin.left + margin.right);
  const height = 310;
  const innerHeight = height - margin.top - margin.bottom;
  const x = d3.scaleLinear().domain([0, data.makespan]).range([margin.left, width - margin.right]);
  const y = d3.scaleBand().domain(['Machine']).range([margin.top, margin.top + innerHeight]).padding(.28);

  const svg = d3.select(chartRoot).append('svg').attr('viewBox', `0 0 ${width} ${height}`).attr('width', width).attr('height', height);
  const grid = svg.append('g').attr('class', 'grid').attr('transform', `translate(0,${margin.top + innerHeight})`).call(d3.axisBottom(x).ticks(10).tickSize(-innerHeight).tickFormat(''));
  const axis = svg.append('g').attr('class', 'axis').attr('transform', `translate(0,${margin.top + innerHeight})`).call(d3.axisBottom(x).ticks(10));
  svg.append('g').attr('class', 'axis').attr('transform', `translate(${margin.left},0)`).call(d3.axisLeft(y));

  const segments = jobs.flatMap(job => {
    const items = [];
    if (job.idleEnd > job.idleStart) items.push({ type: 'idle', start: job.idleStart, end: job.idleEnd, job });
    if (job.setupEnd > job.setupStart) items.push({ type: 'setup', start: job.setupStart, end: job.setupEnd, job });
    items.push({ type: 'processing', start: job.processingStart, end: job.end, job });
    return items;
  });

  const bars = svg.append('g').selectAll('rect').data(segments).join('rect')
    .attr('class', d => `bar ${d.type}`)
    .attr('x', d => x(d.start))
    .attr('y', y('Machine'))
    .attr('width', d => Math.max(1, x(d.end) - x(d.start)))
    .attr('height', y.bandwidth())
    .on('mouseenter', (event, d) => showTooltip(event, d))
    .on('mousemove', moveTooltip)
    .on('mouseleave', hideTooltip)
    .on('click', (event, d) => {
      bars.classed('selected', item => item.job === d.job);
      selectedJob.textContent = `Job ${d.job.job} · ${d.type}`;
    });

  svg.append('g').selectAll('text').data(jobs).join('text')
    .attr('class', 'bar-label')
    .attr('x', d => (x(d.processingStart) + x(d.end)) / 2)
    .attr('y', y('Machine') + y.bandwidth() / 2 + 4)
    .attr('text-anchor', 'middle')
    .text(d => x(d.end) - x(d.processingStart) > 28 ? `J${d.job}` : '');

  const zoom = d3.zoom().scaleExtent([1, 30]).translateExtent([[0, 0], [width, height]]).extent([[margin.left, 0], [width - margin.right, height]])
    .on('zoom', event => {
      const nextX = event.transform.rescaleX(x);
      axis.call(d3.axisBottom(nextX).ticks(10));
      grid.call(d3.axisBottom(nextX).ticks(10).tickSize(-innerHeight).tickFormat(''));
      bars.attr('x', d => nextX(d.start)).attr('width', d => Math.max(1, nextX(d.end) - nextX(d.start)));
      svg.selectAll('.bar-label').attr('x', d => (nextX(d.processingStart) + nextX(d.end)) / 2);
    });
  svg.call(zoom);
}

function showTooltip(event, segment) {
  const job = segment.job;
  tooltip.textContent = `Job ${job.job} · ${segment.type}\n${segment.start} → ${segment.end}\nSetup ${job.setup} · Processing ${job.processing}`;
  tooltip.style.display = 'block';
  moveTooltip(event);
}
function moveTooltip(event) { tooltip.style.left = `${event.clientX + 14}px`; tooltip.style.top = `${event.clientY + 14}px`; }
function hideTooltip() { tooltip.style.display = 'none'; }
