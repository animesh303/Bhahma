// Copyright 2026 The Bhahma Authors.

// Bhahma's local new tab page (NAV-R7): shortcuts and recently closed tabs,
// from local data only. Favicons come from the local favicon database, with
// the Google favicon server fallback off, so the page makes no requests.

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {ClosedEntry, Shortcut} from './ntp.mojom-webui.js';
import {PageHandler} from './ntp.mojom-webui.js';

const handler = PageHandler.getRemote();
const strings = getRequiredElement<HTMLTemplateElement>('strings').dataset;

function faviconUrl(pageUrl: string, size: number): string {
  const params = new URLSearchParams({
    size: String(size),
    scaleFactor: `${window.devicePixelRatio}x`,
    pageUrl,
    allowGoogleServerFallback: '0',
  });
  return `chrome://favicon2/?${params}`;
}

function isWebUrl(url: string): boolean {
  return url.startsWith('https://') || url.startsWith('http://');
}

function renderShortcuts(shortcuts: Shortcut[]) {
  const list = getRequiredElement<HTMLUListElement>('shortcuts');
  list.replaceChildren();
  for (const shortcut of shortcuts) {
    if (!isWebUrl(shortcut.url)) {
      continue;
    }
    const item = document.createElement('li');
    const link = document.createElement('a');
    link.href = shortcut.url;
    link.title = shortcut.url;
    const icon = document.createElement('img');
    icon.src = faviconUrl(shortcut.url, 20);
    icon.alt = '';
    const label = document.createElement('span');
    label.textContent = shortcut.title;
    link.append(icon, label);
    item.appendChild(link);
    list.appendChild(item);
  }
  getRequiredElement('no-shortcuts').hidden = list.children.length > 0;
}

function renderClosed(entries: ClosedEntry[]) {
  const list = getRequiredElement<HTMLUListElement>('closed');
  list.replaceChildren();
  for (const entry of entries) {
    const item = document.createElement('li');
    const button = document.createElement('button');
    const icon = document.createElement('img');
    icon.alt = '';
    if (isWebUrl(entry.url)) {
      icon.src = faviconUrl(entry.url, 16);
    }
    const title = document.createElement('span');
    title.className = 'title';
    title.textContent = entry.title;
    button.append(icon, title);
    if (entry.tabCount > 1) {
      const count = document.createElement('span');
      count.className = 'count';
      count.textContent = `${entry.tabCount} ${strings['tabsSuffix'] || ''}`;
      button.appendChild(count);
    }
    button.addEventListener('click', () => handler.restoreClosed(entry.id));
    item.appendChild(button);
    list.appendChild(item);
  }
  getRequiredElement('closed-section').hidden = entries.length === 0;
}

// A theme's background image (NAV-R10). The URL comes from the browser
// (chrome://theme), never from the page.
function applyThemeImage() {
  const url = strings['themeImage'];
  if (!url || !url.startsWith('chrome://theme/')) {
    return;
  }
  // On the root element: its background covers the whole window, while the
  // body's would end with the page's content.
  const root = document.documentElement.style;
  root.backgroundImage = `url("${url}")`;
  root.backgroundRepeat = strings['themeImageRepeat'] || 'no-repeat';
  root.backgroundPosition = strings['themeImagePosition'] || 'center center';
  document.body.dataset['themeImage'] = 'true';
}

async function load() {
  const [{shortcuts}, {entries}] = await Promise.all(
      [handler.getShortcuts(), handler.getRecentlyClosed()]);
  renderShortcuts(shortcuts);
  renderClosed(entries);
  document.body.dataset['loaded'] = 'true';
}

applyThemeImage();
load();
