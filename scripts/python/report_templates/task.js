const data = JSON.parse(document.getElementById('payload').textContent);
const byId = id => document.getElementById(id);

function formatNumber(value, precision = 6) {
  if (value === null || value === undefined || !Number.isFinite(Number(value))) return '—';
  return Number(value).toPrecision(precision).replace(/(?:\.0+|(?:(\.\d*?)0+))(?=e|$)/, '$1');
}

function escapeHtml(value) {
  return String(value).replace(/[&<>"']/g, char => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  })[char]);
}

function selectedRun() {
  return data.runs.find(run => String(run.run_id) === byId('runSelect').value) || data.runs[0];
}

function tracesForRun(runId) {
  return data.traces.filter(trace => !trace.legacy && String(trace.run_id) === String(runId));
}

function selectedTrace() {
  const value = byId('traceSelect').value;
  const [kind, chainText] = value.split(':');
  const chain = Number(chainText);
  return data.traces.find(trace =>
    trace.chain === chain && (kind === 'legacy' ? trace.legacy : !trace.legacy && String(trace.run_id) === String(selectedRun()?.run_id))
  ) || null;
}

function updateRunOptions() {
  const run = selectedRun();
  const exact = run ? tracesForRun(run.run_id) : [];
  const legacy = data.traces.filter(trace => trace.legacy);
  const options = [
    ...exact.map(trace => ({ value: `exact:${trace.chain}`, label: `Трасса запуска ${run.run_id}, chain ${trace.chain}` })),
    ...legacy.map(trace => ({ value: `legacy:${trace.chain}`, label: `Старый лог без run_id, chain ${trace.chain}` })),
  ];

  byId('traceSelect').innerHTML = options.map(option =>
    `<option value="${option.value}">${escapeHtml(option.label)}</option>`
  ).join('');
  byId('traceSelect').disabled = options.length === 0;
  byId('traceSourceNote').textContent = exact.length
    ? 'Показана трасса, связанная с выбранным run_id.'
    : legacy.length
      ? 'Найден старый лог без run_id. Его нельзя достоверно сопоставить с одним из повторных запусков.'
      : 'Для выбранного запуска трасса не найдена.';
}

function renderRunInfo(run) {
  const before = run.sa_e_before_local;
  const gain = before != null && run.sa_e != null ? before - run.sa_e : null;
  const localMetrics = run.local_evaluations != null ? `
    <article class="metric"><div class="label">Энергия до уточнения</div><div class="value">${formatNumber(before)}</div></article>
    <article class="metric"><div class="label">Выигрыш по энергии</div><div class="value">${formatNumber(gain)}</div></article>
    <article class="metric"><div class="label">Вычислений при уточнении</div><div class="value">${run.local_evaluations}</div></article>` : '';
  byId('runMeta').innerHTML = `
    <article class="metric"><div class="label">SA_E</div><div class="value">${formatNumber(run.sa_e)}</div></article>
    <article class="metric"><div class="label">OPT_E</div><div class="value">${formatNumber(run.opt_e)}</div></article>
    <article class="metric"><div class="label">|SA_E − OPT_E|</div><div class="value">${formatNumber(run.dif)}</div></article>
    <article class="metric"><div class="label">L1 distance</div><div class="value">${formatNumber(run.point_dist_l1)}</div></article>
    <article class="metric"><div class="label">L2 distance</div><div class="value">${formatNumber(run.point_dist_l2)}</div></article>
    <article class="metric"><div class="label">Max distance (L∞)</div><div class="value">${formatNumber(run.point_dist_linf)}</div></article>
    ${localMetrics}`;

  const saPoint = run.sa_point ? run.sa_point.map(value => formatNumber(value, 8)).join(', ') : '—';
  const optPoint = run.opt_point ? run.opt_point.map(value => formatNumber(value, 8)).join(', ') : '—';
  byId('runPoint').textContent = `SA_POINT = ${saPoint};\nOPT_POINT = ${optPoint}`;
}

function renderPlot(elementId, figure) {
  const element = byId(elementId);
  if (!figure || !figure.data?.length) {
    Plotly.purge(element);
    element.textContent = 'Нет данных для графика';
    element.classList.add('empty');
    return;
  }
  element.classList.remove('empty');
  Plotly.react(element, figure.data, figure.layout, {
    responsive: true,
    displaylogo: false,
    scrollZoom: true,
  });
}

function renderRows(elementId, rows) {
  const body = byId(elementId);
  if (!rows.length) {
    body.innerHTML = '<tr><td colspan="8">Нет записей</td></tr>';
    return;
  }
  body.innerHTML = rows.map(row => `
    <tr>
      <td>${row.k}</td>
      <td>${formatNumber(row.T)}</td>
      <td>${formatNumber(row.E_cur)}</td>
      <td>${formatNumber(row.E_cand)}</td>
      <td>${formatNumber(row.E_best)}</td>
      <td>${row.accepted === null ? '—' : row.accepted ? 'да' : 'нет'}</td>
      <td>${row.new_best === null ? '—' : row.new_best ? 'да' : 'нет'}</td>
      <td class="point">${row.cur_point ? escapeHtml(row.cur_point.map(value => formatNumber(value, 7)).join(', ')) : '—'}</td>
    </tr>`).join('');
}

function renderTrace() {
  const trace = selectedTrace();
  if (!trace) {
    byId('traceStats').textContent = '';
    byId('traceFilename').textContent = '';
    renderPlot('energyChart', null);
    renderPlot('tempChart', null);
    renderRows('firstRows', []);
    renderRows('lastRows', []);
    byId('firstTitle').textContent = 'Сохранённые итерации';
    byId('lastBlock').hidden = true;
    return;
  }

  byId('traceStats').innerHTML = `
    <span class="tag">Записей: ${trace.row_count}</span>
    <span class="tag">Принято среди записей: ${trace.accepted_count}</span>
    <span class="tag">Новых best среди записей: ${trace.new_best_count}</span>`;
  byId('traceFilename').textContent = `Файл: ${trace.filename}`;
  renderPlot('energyChart', trace.energy_figure);
  renderPlot('tempChart', trace.temperature_figure);

  renderRows('firstRows', trace.first_rows);
  renderRows('lastRows', trace.last_rows);
  byId('firstTitle').textContent = trace.last_rows.length
    ? 'Первые 10 сохранённых итераций'
    : 'Все сохранённые итерации';
  byId('lastBlock').hidden = !trace.last_rows.length;
}

function updateRun() {
  const run = selectedRun();
  if (!run) return;
  renderRunInfo(run);
  updateRunOptions();
  renderTrace();
}

byId('runSelect').addEventListener('change', updateRun);
byId('traceSelect').addEventListener('change', renderTrace);
updateRun();
