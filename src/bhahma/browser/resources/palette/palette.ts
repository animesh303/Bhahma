// Copyright 2026 The Bhahma Authors.

// The Ctrl+K command palette (NAV-R5). Every keystroke asks the browser for
// ranked results; Enter activates the selected one, the arrow keys move the
// selection and Esc closes.

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {Result} from './palette.mojom-webui.js';
import {PageHandler, ResultKind} from './palette.mojom-webui.js';

const handler = PageHandler.getRemote();
const input = getRequiredElement<HTMLInputElement>('query');
const list = getRequiredElement<HTMLUListElement>('results');
const empty = getRequiredElement<HTMLParagraphElement>('empty');
const kinds = getRequiredElement<HTMLTemplateElement>('kinds').dataset;

let results: Result[] = [];
let selected = 0;
// Answers can arrive out of order; only the latest query's answer is shown.
let latestQuery = 0;
let shown = false;

function kindLabel(kind: ResultKind): string {
  switch (kind) {
    case ResultKind.kTab:
      return kinds['tab'] || '';
    case ResultKind.kCommand:
      return kinds['command'] || '';
    case ResultKind.kBookmark:
      return kinds['bookmark'] || '';
    case ResultKind.kHistory:
      return kinds['history'] || '';
    case ResultKind.kSetting:
      return kinds['setting'] || '';
    case ResultKind.kAws:
      return kinds['aws'] || '';
    case ResultKind.kExtension:
      return kinds['extension'] || '';
    default:
      return '';
  }
}

// Builds the title with the matched characters wrapped in <mark>. Positions
// are UTF-16 indices, which is what JavaScript strings use.
function renderTitle(element: HTMLElement, title: string, matches: number[]) {
  const marked = new Set(matches);
  let run = '';
  let runMarked = false;
  const flush = () => {
    if (!run) {
      return;
    }
    if (runMarked) {
      const mark = document.createElement('mark');
      mark.textContent = run;
      element.appendChild(mark);
    } else {
      element.appendChild(document.createTextNode(run));
    }
    run = '';
  };
  for (let i = 0; i < title.length; i++) {
    const isMarked = marked.has(i);
    if (isMarked !== runMarked) {
      flush();
      runMarked = isMarked;
    }
    run += title[i];
  }
  flush();
}

function updateSelection() {
  const items = list.children;
  for (let i = 0; i < items.length; i++) {
    const item = items[i] as HTMLElement;
    const isSelected = i === selected;
    item.setAttribute('aria-selected', String(isSelected));
    if (isSelected) {
      input.setAttribute('aria-activedescendant', item.id);
      item.scrollIntoView({block: 'nearest'});
    }
  }
}

function render() {
  list.replaceChildren();
  results.forEach((result, index) => {
    const item = document.createElement('li');
    item.className = 'result';
    item.id = `result-${index}`;
    item.setAttribute('role', 'option');

    const text = document.createElement('div');
    text.className = 'text';
    const title = document.createElement('span');
    title.className = 'title';
    renderTitle(title, result.title, result.titleMatches);
    text.appendChild(title);
    if (result.subtitle) {
      const subtitle = document.createElement('span');
      subtitle.className = 'subtitle';
      subtitle.textContent = result.subtitle;
      text.appendChild(subtitle);
    }
    item.appendChild(text);

    const kind = document.createElement('span');
    kind.className = 'kind';
    kind.textContent = kindLabel(result.kind);
    item.appendChild(kind);

    item.addEventListener('mousemove', () => {
      if (selected !== index) {
        selected = index;
        updateSelection();
      }
    });
    item.addEventListener('click', () => activate(index));
    list.appendChild(item);
  });
  empty.hidden = results.length > 0 || input.value.trim() === '';
  selected = 0;
  updateSelection();
}

async function runQuery() {
  const id = ++latestQuery;
  const {results: answer} = await handler.query(input.value);
  if (id !== latestQuery) {
    return;
  }
  results = answer;
  render();
  if (!shown) {
    shown = true;
    handler.showUI();
  }
}

function activate(index: number) {
  const result = results[index];
  if (result) {
    handler.activate(result.id);
  }
}

input.addEventListener('input', () => {
  runQuery();
});

input.addEventListener('keydown', (event: KeyboardEvent) => {
  switch (event.key) {
    case 'ArrowDown':
      if (results.length) {
        selected = (selected + 1) % results.length;
        updateSelection();
      }
      event.preventDefault();
      break;
    case 'ArrowUp':
      if (results.length) {
        selected = (selected - 1 + results.length) % results.length;
        updateSelection();
      }
      event.preventDefault();
      break;
    case 'Enter':
      activate(selected);
      event.preventDefault();
      break;
    case 'Escape':
      handler.close();
      event.preventDefault();
      break;
  }
});

// The bubble keeps this page between uses: start fresh each time it shows.
// Each time the bubble opens again it waits for showUI(), like the first time.
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') {
    input.value = '';
    input.focus();
    shown = false;
    runQuery();
  }
});

input.focus();
runQuery();
