// Copyright 2026 The Bhahma Authors.
//
// Registers the linkify content script on every page except the hosts the
// user turned it off for (PAL-R7 AC3), and opens ARNs through
// chrome://bhahma-arn, which turns them into console URLs in C++ (PAL-R2).

const SCRIPT_ID = 'bhahma-linkify';

async function disabledHosts() {
  const {disabledHosts = []} = await chrome.storage.local.get('disabledHosts');
  return disabledHosts;
}

async function register() {
  const hosts = await disabledHosts();
  const existing =
      await chrome.scripting.getRegisteredContentScripts({ids: [SCRIPT_ID]});
  if (existing.length) {
    await chrome.scripting.unregisterContentScripts({ids: [SCRIPT_ID]});
  }
  await chrome.scripting.registerContentScripts([{
    id: SCRIPT_ID,
    matches: ['http://*/*', 'https://*/*', 'file://*/*'],
    excludeMatches: hosts.flatMap(h => [`http://${h}/*`, `https://${h}/*`]),
    js: ['linkify.js'],
    runAt: 'document_idle',
    allFrames: true,
    persistAcrossSessions: false,
  }]);
}

const ready = register();

chrome.runtime.onMessage.addListener((message, sender, sendResponse) => {
  if (!sender.tab || typeof message !== 'object' || message === null) {
    return;
  }
  if (message.type === 'open' && typeof message.arn === 'string' &&
      message.arn.startsWith('arn:') && message.arn.length < 2048) {
    chrome.tabs.create({
      url: 'chrome://bhahma-arn/?arn=' + encodeURIComponent(message.arn),
      index: sender.tab.index + 1,
      openerTabId: sender.tab.id,
    });
  } else if (message.type === 'disableHost' &&
             typeof message.host === 'string' &&
             /^[a-z0-9.-]{1,253}$/i.test(message.host)) {
    (async () => {
      const hosts = await disabledHosts();
      if (!hosts.includes(message.host)) {
        hosts.push(message.host);
        await chrome.storage.local.set({disabledHosts: hosts});
      }
      await register();
      sendResponse({ok: true});
    })();
    return true;
  } else if (message.type === 'ready') {
    ready.then(() => sendResponse({ok: true}));
    return true;
  }
});
