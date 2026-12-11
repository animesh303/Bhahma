// Copyright 2026 The Bhahma Authors.
//
// Console guard service worker (GUARD-R3). The browser writes each container
// tab's guard context into this extension's chrome.storage.session under
// "tab:<tabId>" (//bhahma/browser/guardrails). Content scripts cannot read
// session storage, so they ask here; the page never sees other tabs' data.
// Errors from the content script are kept in a 20-entry ring under
// "diagnostics" (in memory only), which the settings page shows (AC2).

const RING_SIZE = 20;

async function addDiagnostic(text) {
  const {diagnostics = []} = await chrome.storage.session.get('diagnostics');
  diagnostics.push(text);
  await chrome.storage.session.set(
      {diagnostics: diagnostics.slice(-RING_SIZE)});
}

chrome.runtime.onMessage.addListener((message, sender, sendResponse) => {
  if (!sender.tab || typeof sender.tab.id !== 'number' ||
      typeof message !== 'object' || message === null) {
    return;
  }
  if (message.type === 'context') {
    const key = 'tab:' + sender.tab.id;
    chrome.storage.session.get(key).then(
        items => sendResponse(items[key] || null),
        () => sendResponse(null));
    return true;
  }
  if (message.type === 'diag' && typeof message.message === 'string') {
    let where = '';
    try {
      const url = new URL(sender.url);
      where = url.host + url.pathname;
    } catch (e) {
    }
    addDiagnostic(new Date().toISOString() + ' ' + where.slice(0, 200) +
                  ': ' + message.message.slice(0, 300))
        .then(() => sendResponse({ok: true}), () => sendResponse({ok: false}));
    return true;
  }
});
