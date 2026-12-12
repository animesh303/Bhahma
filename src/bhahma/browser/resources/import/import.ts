// Copyright 2026 The Bhahma Authors.

// bhahma://import (COMPAT-R6).

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {Extension, ImportResult, Source} from './import.mojom-webui.js';
import {PageHandler} from './import.mojom-webui.js';

const handler = PageHandler.getRemote();

function el<T extends HTMLElement>(id: string): T {
  return getRequiredElement<T>(id);
}

function text(key: string): string {
  return document.body.dataset[key] || '';
}

function selected(): string {
  return el<HTMLSelectElement>('source').value;
}

function renderExtensions(extensions: Extension[]) {
  const list = el('extensions');
  list.textContent = '';
  for (const extension of extensions) {
    const item = document.createElement('li');
    const name = document.createElement('span');
    name.textContent = extension.name;
    const link = document.createElement('a');
    link.href = extension.storeUrl;
    link.target = '_blank';
    link.rel = 'noopener';
    link.textContent = text('install');
    item.append(name, link);
    list.appendChild(item);
  }
  el('no-extensions').hidden = extensions.length > 0;
  el('extensions-section').hidden = false;
  list.dataset['count'] = String(extensions.length);
}

async function loadExtensions() {
  const {extensions} = await handler.listExtensions(selected());
  renderExtensions(extensions);
}

function renderResult(result: ImportResult) {
  el('status').textContent = `${text('imported')}: ${result.bookmarks} ` +
      `${text('bookmarksCount')}, ${result.history} ${text('historyCount')}, ` +
      `${result.searchEngines} ${text('enginesCount')}.`;
  el('where').hidden = result.bookmarks === 0;
  const errors = el('errors');
  errors.textContent = '';
  for (const message of result.errors) {
    const item = document.createElement('li');
    item.textContent = message;
    errors.appendChild(item);
  }
  document.body.dataset['done'] = 'true';
}

async function runImport() {
  const button = el<HTMLButtonElement>('import');
  button.disabled = true;
  delete document.body.dataset['done'];
  el('status').textContent = text('importing');
  const {result} = await handler.import(
      selected(), el<HTMLInputElement>('opt-bookmarks').checked,
      el<HTMLInputElement>('opt-history').checked,
      el<HTMLInputElement>('opt-engines').checked);
  renderResult(result);
  button.disabled = false;
}

async function init() {
  el('import').addEventListener('click', runImport);
  el('source').addEventListener('change', loadExtensions);
  el('passwords').addEventListener('click', () => handler.openPasswordImport());
  const {sources, userDataDir}: {sources: Source[], userDataDir: string} =
      await handler.getSources();
  const select = el<HTMLSelectElement>('source');
  for (const source of sources) {
    const option = document.createElement('option');
    option.value = source.id;
    option.textContent = source.name;
    select.appendChild(option);
  }
  el('user-data-dir').textContent = userDataDir;
  el('no-chrome').hidden = sources.length > 0;
  el('form').hidden = sources.length === 0;
  if (sources.length > 0) {
    await loadExtensions();
  }
  document.body.dataset['ready'] = 'true';
}

init();
