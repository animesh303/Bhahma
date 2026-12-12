// Copyright 2026 The Bhahma Authors.

// chrome://bhahma-aws-panel: the AWS side panel's Logs, CLI and Cost tabs
// (specs/07-aws-side-panel). All commands run in the browser process; this
// page only sends the typed line and shows the streamed output.

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {ActiveContainer, CliStatus, CostReport, PanelState, Profile, RunResponse, RunResult} from './aws_panel.mojom-webui.js';
import {CliState, CostStatus, PageCallbackRouter, PageHandler, RunObserverCallbackRouter, RunStatus} from './aws_panel.mojom-webui.js';

const handler = PageHandler.getRemote();
const callbackRouter = new PageCallbackRouter();

// PANEL-R3 AC2: the log view keeps at most this many lines.
const MAX_LOG_LINES = 10000;

function el<T extends HTMLElement>(id: string): T {
  return getRequiredElement<T>(id);
}

function text(key: string): string {
  return document.body.dataset[key] || '';
}

let profiles: Profile[] = [];
let active: ActiveContainer|null = null;
let cliRunId = 0;
let tailRunId = 0;
let pendingConfirm: string|null = null;
let costLoadedFor: string|null = null;

// Tabs ----------------------------------------------------------------------

type TabName = 'logs'|'cli'|'cost';
let currentTab: TabName = 'cli';

function selectTab(tab: TabName) {
  currentTab = tab;
  for (const name of ['logs', 'cli', 'cost'] as TabName[]) {
    const button = el<HTMLButtonElement>(`tab-${name}`);
    button.setAttribute('aria-selected', String(name === tab));
    button.tabIndex = name === tab ? 0 : -1;
  }
  updatePanels();
  if (tab === 'cost') {
    loadCost(false);
  }
}

let cliAvailable = false;

function updatePanels() {
  for (const name of ['logs', 'cli', 'cost'] as TabName[]) {
    el(`panel-${name}`).hidden = !cliAvailable || name !== currentTab;
  }
}

// Profile and region --------------------------------------------------------

function selectedProfile(): string {
  return el<HTMLSelectElement>('profile').value;
}

function selectedRegion(): string {
  return el<HTMLInputElement>('region').value.trim();
}

function renderProfiles() {
  const select = el<HTMLSelectElement>('profile');
  const previous = select.value;
  select.textContent = '';
  const fallback = document.createElement('option');
  fallback.value = '';
  fallback.textContent = text('defaultProfile');
  select.appendChild(fallback);
  for (const profile of profiles) {
    const option = document.createElement('option');
    option.value = profile.name;
    option.textContent = profile.env === 'prod' ?
        `${profile.name} (PROD)` :
        profile.name;
    select.appendChild(option);
  }
  select.value = profiles.some(p => p.name === previous) ? previous : '';
}

function applyActive(container: ActiveContainer, history: string[]) {
  active = container;
  // PANEL-R1: the selectors default to the active tab's container.
  const select = el<HTMLSelectElement>('profile');
  select.value =
      profiles.some(p => p.name === container.profile) ? container.profile : '';
  el<HTMLInputElement>('region').value = container.region;
  renderHistory(history);
  costLoadedFor = null;
  if (currentTab === 'cost') {
    loadCost(false);
  }
}

function renderHistory(history: string[]) {
  const list = el<HTMLDataListElement>('cli-history');
  list.textContent = '';
  for (const entry of history) {
    const option = document.createElement('option');
    option.value = entry;
    list.appendChild(option);
  }
}

// CLI status (PANEL-R5) -----------------------------------------------------

function applyCli(status: CliStatus) {
  el('checking').hidden = status.state !== CliState.kChecking;
  cliAvailable = status.state === CliState.kAvailable;
  const missing = status.state === CliState.kNotFound ||
      status.state === CliState.kTooOld;
  el('no-cli').hidden = !missing;
  el('targets').hidden = !cliAvailable;
  el('tabs').hidden = !cliAvailable;
  el('no-cli-text').textContent =
      status.state === CliState.kTooOld ? text('tooOld') : text('noCli');
  document.body.dataset['cli'] = String(status.state);
  updatePanels();
}

// Streaming output ----------------------------------------------------------

// The output view shows at most this much; a 5 MB run stays responsive.
const MAX_SHOWN_CHARS = 1024 * 1024;

interface PendingOutput {
  parts: Array<{text: string, isStderr: boolean}>;
  timer: number;
}
const pendingOutput = new Map<HTMLElement, PendingOutput>();

// Batches DOM updates (one layout per 100 ms, not one per chunk).
function appendOutput(pre: HTMLElement, chunk: string, isStderr: boolean) {
  let pending = pendingOutput.get(pre);
  if (!pending) {
    pending = {parts: [], timer: 0};
    pendingOutput.set(pre, pending);
  }
  const last = pending.parts[pending.parts.length - 1];
  if (last && last.isStderr === isStderr) {
    last.text += chunk;
  } else {
    pending.parts.push({text: chunk, isStderr});
  }
  if (!pending.timer) {
    pending.timer = setTimeout(() => flushOutput(pre), 100);
  }
}

function flushOutput(pre: HTMLElement) {
  const pending = pendingOutput.get(pre);
  if (!pending) {
    return;
  }
  clearTimeout(pending.timer);
  pendingOutput.delete(pre);
  for (const part of pending.parts) {
    const span = document.createElement('span');
    if (part.isStderr) {
      span.className = 'stderr';
    }
    span.textContent = part.text.length > MAX_SHOWN_CHARS ?
        part.text.slice(-MAX_SHOWN_CHARS) :
        part.text;
    pre.appendChild(span);
  }
  // Drop the oldest output past the cap.
  let shown = pre.textContent?.length || 0;
  while (shown > MAX_SHOWN_CHARS && pre.firstChild &&
         pre.firstChild !== pre.lastChild) {
    shown -= pre.firstChild.textContent?.length || 0;
    pre.removeChild(pre.firstChild);
    pre.dataset['clipped'] = 'true';
  }
  pre.scrollTop = pre.scrollHeight;
}

function exitText(result: RunResult): string {
  if (result.cancelled) {
    return text('cancelled');
  }
  if (result.timedOut) {
    return text('timedOut');
  }
  return `${text('exitCode')} ${result.exitCode}`;
}

function appendStatus(pre: HTMLElement, message: string) {
  flushOutput(pre);
  const div = document.createElement('div');
  div.className = 'status';
  div.textContent = message;
  pre.appendChild(div);
  pre.scrollTop = pre.scrollHeight;
}

// CLI tab (PANEL-R2, GUARD-R4) ----------------------------------------------

function setCliRunning(running: boolean) {
  el<HTMLButtonElement>('cli-run').disabled = running;
  el<HTMLButtonElement>('cli-cancel').disabled = !running;
  document.body.dataset['cliRunning'] = String(running);
}

function showCliError(message: string) {
  const error = el('cli-error');
  error.textContent = message;
  error.hidden = message === '';
}

async function runCli(input: string, confirmed: boolean) {
  showCliError('');
  const router = new RunObserverCallbackRouter();
  const output = el('cli-output');
  let bytes = 0;
  document.body.dataset['cliTruncated'] = 'false';
  router.onOutput.addListener((isStderr: boolean, chunk: string) => {
    appendOutput(output, chunk, isStderr);
    bytes += chunk.length;
    output.dataset['chars'] = String(bytes);
  });
  router.onExit.addListener((result: RunResult) => {
    document.body.dataset['cliTruncated'] = String(result.truncated);
    if (result.truncated) {
      appendStatus(output, text('truncated'));
    }
    appendStatus(output, exitText(result));
    cliRunId = 0;
    setCliRunning(false);
    router.$.close();
  });
  const {response}: {response: RunResponse} = await handler.runCli(
      input, selectedProfile(), selectedRegion(), confirmed,
      router.$.bindNewPipeAndPassRemote());
  switch (response.status) {
    case RunStatus.kStarted:
      cliRunId = response.runId;
      setCliRunning(true);
      appendStatus(output, `$ ${input}`);
      renderHistory(response.history);
      return;
    case RunStatus.kNeedsConfirmation:
      router.$.close();
      askConfirmation(input, response);
      return;
    default:
      router.$.close();
      showCliError(response.message);
  }
}

function askConfirmation(input: string, response: RunResponse) {
  pendingConfirm = input;
  el('confirm-command').textContent = response.command;
  const expected = response.accountId || response.profile;
  el('confirm-target').textContent =
      `${response.profile}${response.accountId ? ' · ' + response.accountId : ''}`;
  const field = el<HTMLInputElement>('confirm-input');
  field.value = '';
  field.placeholder = expected;
  field.dataset['expected'] = expected;
  el<HTMLButtonElement>('confirm-run').disabled = true;
  el('confirm').hidden = false;
  document.body.dataset['confirming'] = 'true';
  field.focus();
}

function closeConfirmation() {
  pendingConfirm = null;
  el('confirm').hidden = true;
  document.body.dataset['confirming'] = 'false';
}

// Logs tab (PANEL-R3) -------------------------------------------------------

let logLines: string[] = [];
let logPartial = '';
let logPaused = false;
let logRenderQueued = false;

function addLogText(chunk: string) {
  const parts = (logPartial + chunk).split(/\r?\n/);
  logPartial = parts.pop() || '';
  logLines.push(...parts);
  if (logLines.length > MAX_LOG_LINES) {
    logLines.splice(0, logLines.length - MAX_LOG_LINES);
  }
  queueLogRender();
}

function queueLogRender() {
  if (logPaused || logRenderQueued) {
    return;
  }
  logRenderQueued = true;
  // A timer, not requestAnimationFrame: the panel may be hidden or not yet
  // painted, and the tail must still keep up.
  setTimeout(() => {
    logRenderQueued = false;
    renderLog();
  }, 50);
}

function renderLog() {
  const pre = el('log-output');
  const atBottom = pre.scrollTop + pre.clientHeight >= pre.scrollHeight - 4;
  pre.textContent = logLines.join('\n') + (logPartial ? '\n' + logPartial : '');
  pre.dataset['lines'] = String(logLines.length);
  if (atBottom) {
    pre.scrollTop = pre.scrollHeight;
  }
}

function setTailRunning(running: boolean) {
  el<HTMLButtonElement>('log-start').disabled = running;
  el<HTMLButtonElement>('log-stop').disabled = !running;
  el<HTMLButtonElement>('log-pause').disabled = !running;
  document.body.dataset['tailRunning'] = String(running);
  if (!running) {
    setPaused(false);
  }
}

function setPaused(paused: boolean) {
  logPaused = paused;
  el('log-pause').textContent =
      paused ? text('resumeLabel') : text('pauseLabel');
  if (!paused) {
    queueLogRender();
  }
}

function showLogError(message: string) {
  const error = el('log-error');
  error.textContent = message;
  error.hidden = message === '';
}

async function startTail() {
  showLogError('');
  const router = new RunObserverCallbackRouter();
  router.onOutput.addListener((isStderr: boolean, chunk: string) => {
    if (isStderr) {
      showLogError(chunk.trim());
    }
    addLogText(chunk);
  });
  router.onExit.addListener((_result: RunResult) => {
    tailRunId = 0;
    setTailRunning(false);
    router.$.close();
  });
  const {response} = await handler.startTail(
      selectedProfile(), selectedRegion(),
      el<HTMLInputElement>('log-group').value.trim(),
      el<HTMLInputElement>('log-filter').value,
      el<HTMLSelectElement>('log-since').value,
      router.$.bindNewPipeAndPassRemote());
  if (response.status === RunStatus.kStarted) {
    tailRunId = response.runId;
    setTailRunning(true);
  } else {
    router.$.close();
    showLogError(response.message);
  }
}

let groupsRequest = 0;

async function loadLogGroups() {
  const request = ++groupsRequest;
  const {response} = await handler.listLogGroups(
      selectedProfile(), selectedRegion(),
      el<HTMLInputElement>('log-group').value.trim());
  if (request !== groupsRequest) {
    return;
  }
  const list = el<HTMLDataListElement>('log-groups');
  list.textContent = '';
  for (const group of response.groups) {
    const option = document.createElement('option');
    option.value = group;
    list.appendChild(option);
  }
  list.dataset['count'] = String(response.groups.length);
  showLogError(response.error);
}

// Cost tab (PANEL-R4) -------------------------------------------------------

function money(amount: number, currency: string): string {
  try {
    return new Intl.NumberFormat(undefined, {style: 'currency', currency})
        .format(amount);
  } catch {
    return `${amount.toFixed(2)} ${currency}`;
  }
}

function renderCost(report: CostReport) {
  const error = el('cost-error');
  const ok = report.status === CostStatus.kOk;
  error.hidden = ok;
  error.textContent = ok ? '' : report.message;
  el('cost-figures').hidden = !ok;
  const services = el('cost-services');
  services.textContent = '';
  document.body.dataset['costStatus'] = String(report.status);
  if (!ok) {
    el('cost-fetched').textContent = '';
    return;
  }
  el('cost-mtd').textContent = money(report.monthToDate, report.currency);
  el('cost-forecast').textContent = report.hasForecast ?
      money(report.forecastMonthEnd, report.currency) :
      '—';
  for (const service of report.topServices) {
    const item = document.createElement('li');
    item.textContent =
        `${service.service}: ${money(service.amount, report.currency)}`;
    services.appendChild(item);
  }
  el('cost-fetched').textContent =
      `${text('fetchedAt')} ${new Date(report.fetchedAt).toLocaleString()}` +
      (report.fromCache ? ` ${text('cached')}` : '');
  document.body.dataset['costCached'] = String(report.fromCache);
}

async function loadCost(force: boolean) {
  const profile = selectedProfile();
  if (!force && costLoadedFor === profile) {
    return;
  }
  costLoadedFor = profile;
  const {report} = await handler.getCost(profile, force);
  if (costLoadedFor === profile) {
    renderCost(report);
  }
}

// Wiring --------------------------------------------------------------------

function wire() {
  for (const name of ['logs', 'cli', 'cost'] as TabName[]) {
    el(`tab-${name}`).addEventListener('click', () => selectTab(name));
  }
  el('tabs').addEventListener('keydown', (e: KeyboardEvent) => {
    const order: TabName[] = ['logs', 'cli', 'cost'];
    const index = order.indexOf(currentTab);
    if (e.key === 'ArrowRight' || e.key === 'ArrowLeft') {
      const next = order[(index + (e.key === 'ArrowRight' ? 1 : 2)) % 3]!;
      selectTab(next);
      el(`tab-${next}`).focus();
      e.preventDefault();
    }
  });
  el('profile').addEventListener('change', () => {
    costLoadedFor = null;
    if (currentTab === 'cost') {
      loadCost(false);
    }
  });
  el('recheck').addEventListener('click', async () => {
    applyCli({state: CliState.kChecking, version: ''});
    const {status} = await handler.recheckCli();
    applyCli(status);
  });

  el('cli-form').addEventListener('submit', (e: Event) => {
    e.preventDefault();
    const input = el<HTMLInputElement>('cli-input').value.trim();
    if (input && !cliRunId) {
      runCli(input, false);
    }
  });
  el('cli-cancel').addEventListener('click', () => {
    if (cliRunId) {
      handler.cancel(cliRunId);
    }
  });
  el('cli-clear').addEventListener('click', () => {
    flushOutput(el('cli-output'));
    el('cli-output').textContent = '';
    delete el('cli-output').dataset['clipped'];
  });
  el('confirm-input').addEventListener('input', () => {
    const field = el<HTMLInputElement>('confirm-input');
    el<HTMLButtonElement>('confirm-run').disabled =
        field.value.trim() !== field.dataset['expected'];
  });
  el('confirm-run').addEventListener('click', () => {
    const input = pendingConfirm;
    closeConfirmation();
    if (input) {
      runCli(input, true);
    }
  });
  el('confirm-cancel').addEventListener('click', closeConfirmation);

  el('log-start').addEventListener('click', startTail);
  el('log-stop').addEventListener('click', () => {
    if (tailRunId) {
      handler.cancel(tailRunId);
    }
  });
  el('log-pause').addEventListener('click', () => setPaused(!logPaused));
  el('log-clear').addEventListener('click', () => {
    logLines = [];
    logPartial = '';
    renderLog();
  });
  let groupsTimer = 0;
  el('log-group').addEventListener('input', () => {
    clearTimeout(groupsTimer);
    groupsTimer = setTimeout(loadLogGroups, 300);
  });
  el('log-group').addEventListener('focus', () => {
    if (!el('log-groups').dataset['count']) {
      loadLogGroups();
    }
  });
  el('cost-refresh').addEventListener('click', () => loadCost(true));
}

async function init() {
  wire();
  callbackRouter.onActiveContainerChanged.addListener(
      (container: ActiveContainer, history: string[]) => {
        applyActive(container, history);
      });
  callbackRouter.onProfilesChanged.addListener((list: Profile[]) => {
    profiles = list;
    renderProfiles();
    if (active) {
      el<HTMLSelectElement>('profile').value =
          profiles.some(p => p.name === active!.profile) ? active.profile : '';
    }
  });
  handler.setPage(callbackRouter.$.bindNewPipeAndPassRemote());
  const {state}: {state: PanelState} = await handler.getState();
  profiles = state.profiles;
  renderProfiles();
  applyCli(state.cli);
  applyActive(state.active, state.history);
  selectTab('cli');
  document.body.dataset['ready'] = 'true';
  handler.showUI();
}

init();
