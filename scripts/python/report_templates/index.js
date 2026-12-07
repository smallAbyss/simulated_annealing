const data = JSON.parse(document.getElementById('payload').textContent);
const byId = id => document.getElementById(id);

function formatNumber(value, precision = 6) {
  if (value === null || value === undefined || !Number.isFinite(Number(value))) return '—';
  return Number(value).toPrecision(precision).replace(/(?:\.0+|(?:(\.\d*?)0+))(?=e|$)/, '$1');
}

function threshold(id) {
  const value = Number(byId(id).value);
  return Number.isFinite(value) && value > 0 ? value : 1e-3;
}

function median(values) {
  if (!values.length) return null;
  const middle = Math.floor(values.length / 2);
  return values.length % 2
    ? values[middle]
    : (values[middle - 1] + values[middle]) / 2;
}

function updateReport() {
  const energyLimit = threshold('epsE');
  const pointLimit = threshold('epsP');
  const distanceKey = `point_dist_${byId('norm').value}`;
  const tasks = new Map();

  for (const run of data.runs) {
    if (!tasks.has(run.task)) tasks.set(run.task, []);
    tasks.get(run.task).push(run);
  }

  const energyRuns = data.runs.filter(run => run.dif !== null && run.dif < energyLimit).length;
  const pointRuns = data.runs.filter(run => run[distanceKey] !== null && run[distanceKey] < pointLimit).length;
  const energyAny = [...tasks.values()].filter(runs => runs.some(run => run.dif !== null && run.dif < energyLimit)).length;
  const energyAll = [...tasks.values()].filter(runs => runs.length && runs.every(run => run.dif !== null && run.dif < energyLimit)).length;
  const pointAny = [...tasks.values()].filter(runs => runs.some(run => run[distanceKey] !== null && run[distanceKey] < pointLimit)).length;
  const pointAll = [...tasks.values()].filter(runs => runs.length && runs.every(run => run[distanceKey] !== null && run[distanceKey] < pointLimit)).length;

  byId('mRuns').textContent = data.runs.length.toLocaleString();
  byId('mTasks').textContent = tasks.size.toLocaleString();
  byId('mEnergy').textContent = `${energyRuns} / ${data.runs.length}`;
  byId('mPoint').textContent = `${pointRuns} / ${data.runs.length}`;
  byId('energyHint').textContent = `Хотя бы один успешный запуск: ${energyAny}/${tasks.size}; все запуски: ${energyAll}/${tasks.size}`;
  byId('pointHint').textContent = `Хотя бы один успешный запуск: ${pointAny}/${tasks.size}; все запуски: ${pointAll}/${tasks.size}`;

  const energyPercent = data.runs.length ? 100 * energyRuns / data.runs.length : 0;
  const pointPercent = data.runs.length ? 100 * pointRuns / data.runs.length : 0;
  byId('eBar').style.width = `${energyPercent}%`;
  byId('pBar').style.width = `${pointPercent}%`;
  byId('eBarLabel').textContent = `${energyPercent.toFixed(1)}%`;
  byId('pBarLabel').textContent = `${pointPercent.toFixed(1)}%`;

  const summary = [...tasks.entries()].sort(([a], [b]) => a - b).map(([task, runs]) => {
    const energyErrors = runs.map(run => run.dif).filter(value => value !== null).sort((a, b) => a - b);
    const pointErrors = runs.map(run => run[distanceKey]).filter(value => value !== null).sort((a, b) => a - b);
    const energySuccess = runs.filter(run => run.dif !== null && run.dif < energyLimit).length;
    const pointSuccess = runs.filter(run => run[distanceKey] !== null && run[distanceKey] < pointLimit).length;
    return {
      task, runs,
      energySuccess, pointSuccess,
      bestEnergy: energyErrors[0] ?? null,
      medianEnergy: median(energyErrors),
      bestPoint: pointErrors[0] ?? null,
      maxPoint: pointErrors[pointErrors.length - 1] ?? null,
    };
  });

  byId('taskBody').innerHTML = summary.map(item => `
    <tr>
      <td><a href="tasks/task_${item.task}.html">${item.task}</a></td>
      <td>${item.runs.length}</td>
      <td class="${item.energySuccess ? 'good' : 'bad'}">${item.energySuccess}/${item.runs.length}</td>
      <td>${formatNumber(item.bestEnergy)}</td>
      <td>${formatNumber(item.medianEnergy)}</td>
      <td class="${item.pointSuccess ? 'good' : 'bad'}">${item.pointSuccess}/${item.runs.length}</td>
      <td>${formatNumber(item.bestPoint)}</td>
      <td>${formatNumber(item.maxPoint)}</td>
    </tr>`).join('');

  const query = byId('filter').value.trim().toLowerCase();
  const filtered = data.runs.filter(run =>
    !query || String(run.task).includes(query) || String(run.run_id).includes(query)
  );
  byId('runCount').textContent = `${filtered.length} из ${data.runs.length} запусков`;
  byId('runBody').innerHTML = filtered.map(run => {
    const pointDistance = run[distanceKey];
    const energyClass = run.dif === null ? 'neutral' : run.dif < energyLimit ? 'good' : 'bad';
    const pointClass = pointDistance === null ? 'neutral' : pointDistance < pointLimit ? 'good' : 'bad';
    return `
      <tr>
        <td><a href="tasks/task_${run.task}.html">${run.task}</a></td>
        <td>${run.run_id}</td>
        <td>${formatNumber(run.sa_e)}</td>
        <td>${formatNumber(run.opt_e)}</td>
        <td class="${energyClass}">${formatNumber(run.dif)}</td>
        <td>${formatNumber(run.point_dist_l1)}</td>
        <td>${formatNumber(run.point_dist_l2)}</td>
        <td>${formatNumber(run.point_dist_linf)}</td>
        <td class="${pointClass}">${formatNumber(pointDistance)}</td>
        <td>${formatNumber(run.time_s)}</td>
      </tr>`;
  }).join('');
}

['epsE', 'epsP', 'norm', 'filter'].forEach(id => {
  byId(id).addEventListener('input', updateReport);
});
updateReport();
