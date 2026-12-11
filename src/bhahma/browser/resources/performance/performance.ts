// Copyright 2026 The Bhahma Authors.

// bhahma://performance (LEAN-R9). Items are grouped by their Bhahma default:
// resource savers (on by default) first, then optional features (off).

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {Item} from './performance.mojom-webui.js';
import {PageHandler} from './performance.mojom-webui.js';

const handler = PageHandler.getRemote();

function query<T extends Element>(root: ParentNode, selector: string): T {
  const element = root.querySelector<T>(selector);
  if (!element) {
    throw new Error(`Missing ${selector}`);
  }
  return element;
}

function formatMinutes(minutes: number): string {
  if (minutes < 60) {
    return `${minutes} minutes`;
  }
  const hours = minutes / 60;
  return hours === 1 ? '1 hour' : `${hours} hours`;
}

function renderItem(item: Item): HTMLLIElement {
  const template = getRequiredElement<HTMLTemplateElement>('item-template');
  const fragment = template.content.cloneNode(true) as DocumentFragment;
  const row = query<HTMLLIElement>(fragment, 'li');
  row.dataset['id'] = item.id;

  const toggle = query<HTMLInputElement>(row, 'input');
  const switchId = `switch-${item.id}`;
  toggle.id = switchId;
  toggle.checked = item.on;
  toggle.disabled = item.managed || item.overridden;

  const label = query<HTMLLabelElement>(row, '.label');
  label.textContent = item.label;
  label.htmlFor = switchId;
  const cost = query<HTMLElement>(row, '.cost');
  cost.textContent = item.costNote;
  cost.id = `cost-${item.id}`;
  toggle.setAttribute('aria-describedby', cost.id);

  query<HTMLElement>(row, '.changed').hidden =
      item.on === item.defaultOn || item.managed || item.overridden;
  query<HTMLElement>(row, '.restart').hidden = !item.pendingRestart;
  query<HTMLElement>(row, '.managed').hidden = !item.managed;
  query<HTMLElement>(row, '.overridden').hidden = !item.overridden;

  if (item.choices.length) {
    // A drop-down replaces the switch (for example the discard time).
    const select = document.createElement('select');
    select.className = 'choice';
    select.id = switchId;
    select.disabled = item.managed;
    select.setAttribute('aria-describedby', cost.id);
    for (const value of item.choices) {
      const option = new Option(formatMinutes(value), String(value));
      option.selected = value === item.value;
      select.add(option);
    }
    select.addEventListener('change', async () => {
      select.disabled = true;
      render((await handler.setChoice(item.id, Number(select.value))).items);
    });
    toggle.replaceWith(select);
    query<HTMLElement>(row, '.changed').hidden = true;
    return row;
  }

  toggle.addEventListener('change', async () => {
    toggle.disabled = true;
    render((await handler.setItem(item.id, toggle.checked)).items);
  });
  return row;
}

function render(items: Item[]) {
  // Keep keyboard focus on the same switch across re-renders.
  const focusedId =
      (document.activeElement as HTMLElement | null)?.closest('li')?.dataset[
          'id'];

  const saving = getRequiredElement('saving');
  const optional = getRequiredElement('optional');
  saving.replaceChildren(
      ...items.filter(i => i.defaultOn).map(renderItem));
  optional.replaceChildren(
      ...items.filter(i => !i.defaultOn).map(renderItem));

  getRequiredElement('restart-banner').hidden =
      !items.some(i => i.pendingRestart);

  if (focusedId) {
    document.querySelector<HTMLInputElement>(`#switch-${focusedId}`)?.focus();
  }
}

async function refresh() {
  render((await handler.getItems()).items);
}

getRequiredElement('restart').addEventListener('click', () => {
  handler.restart();
});
getRequiredElement('reset').addEventListener('click', async () => {
  render((await handler.resetAll()).items);
});
// Settings can change the same prefs; pick that up when the tab comes back.
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') {
    refresh();
  }
});

refresh();
