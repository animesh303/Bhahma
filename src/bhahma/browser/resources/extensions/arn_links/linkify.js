// Copyright 2026 The Bhahma Authors.
//
// ARN linkify (PAL-R7, PAL-T8). Wraps ARNs in page text in <bhahma-arn>
// elements and shows a hover card: Open in console, Copy, Off on this site.
//   - Only text nodes; never inside inputs, textareas, selects, scripts,
//     styles or contenteditable (AC2).
//   - The first pass and later DOM changes are processed in idle-time batches
//     (MutationObserver + requestIdleCallback) (AC1).
//   - The card's styles live in a shadow root, so page CSS does not change it
//     and its CSS does not leak into the page. Wrapped ARNs carry !important
//     inline styles set through CSSOM (not subject to the page's CSP).
(() => {
  if (window.__bhahmaLinkify) {
    return;
  }
  window.__bhahmaLinkify = true;

  const ARN_RE =
      /arn:(?:aws|aws-us-gov|aws-cn):[a-z0-9-]+:[a-z0-9-]*:(?:\d{12}|aws)?:[^\s"'<>`]+/g;
  const TRAILING = /[.,;:!?)\]}]+$/;
  // Attribute-only, so the check never forces a style recalc (which
  // isContentEditable does) (PAL-R7 AC1, AC2).
  const SKIP = 'script,style,noscript,textarea,input,select,option,template,' +
      'iframe,canvas,svg,math,bhahma-arn,bhahma-arn-card,' +
      '[contenteditable]:not([contenteditable="false"])';
  const TAG = 'bhahma-arn';
  const pending = new Set();
  let scheduled = false;
  let totalMs = 0;

  function skippable(element) {
    return !element || document.designMode === 'on' ||
        element.closest(SKIP) !== null;
  }

  function wrap(textNode) {
    const text = textNode.data;
    ARN_RE.lastIndex = 0;
    let match;
    let last = 0;
    let fragment = null;
    while ((match = ARN_RE.exec(text))) {
      let arn = match[0].replace(TRAILING, '');
      // Keep a closing bracket that belongs to the ARN, e.g. "...:table/(x)".
      if (arn.length < 'arn:aws:s3:::x'.length) {
        continue;
      }
      fragment = fragment || document.createDocumentFragment();
      fragment.append(text.slice(last, match.index));
      const element = document.createElement(TAG);
      element.textContent = arn;
      element.dataset.arn = arn;
      // Inline, not a shadow root per ARN: that cost ~1 ms on first use
      // (PAL-R7 AC1).
      element.style.setProperty('text-decoration', 'underline dotted',
                                'important');
      element.style.setProperty('cursor', 'pointer', 'important');
      fragment.append(element);
      last = match.index + arn.length;
    }
    if (fragment) {
      if (last < text.length) {
        fragment.append(text.slice(last));
      }
      textNode.replaceWith(fragment);
    }
  }

  function scan(root) {
    const start = performance.now();
    collect(root);
    totalMs += performance.now() - start;
  }

  // Only text that contains "arn:" is queued, and the filtering happens in
  // native code (XPath), so plain text nodes never get a JS wrapper in this
  // isolated world. That keeps a page scan well under 2 ms per 1,000 text
  // nodes (PAL-R7 AC1).
  const CANDIDATES = ".//text()[contains(., 'arn:')]";

  function collect(root) {
    if (root.nodeType === Node.TEXT_NODE) {
      if (root.data.includes('arn:')) {
        pending.add(root);
      }
      return;
    }
    if (root.nodeType !== Node.ELEMENT_NODE &&
        root.nodeType !== Node.DOCUMENT_NODE) {
      return;
    }
    const found = document.evaluate(
        CANDIDATES, root, null, XPathResult.UNORDERED_NODE_SNAPSHOT_TYPE, null);
    for (let i = 0; i < found.snapshotLength; i++) {
      pending.add(found.snapshotItem(i));
    }
  }

  function process(deadline) {
    scheduled = false;
    const start = performance.now();
    for (const node of pending) {
      if (deadline && deadline.timeRemaining() < 1) {
        break;
      }
      pending.delete(node);
      if (!node.isConnected || !node.data.includes('arn:') ||
          skippable(node.parentElement)) {
        continue;
      }
      wrap(node);
    }
    totalMs += performance.now() - start;
    // Read by the perf test (PAL-T8) in the page's world.
    document.documentElement.dataset.bhahmaArnStats = totalMs.toFixed(3);
    if (pending.size) {
      schedule();
    }
  }

  function schedule() {
    if (!scheduled) {
      scheduled = true;
      requestIdleCallback(process, {timeout: 1000});
    }
  }

  // The hover card: one per page, created on first use.
  let card = null;
  let cardArn = '';
  let hideTimer = 0;

  function makeCard() {
    const host = document.createElement('bhahma-arn-card');
    const shadow = host.attachShadow({mode: 'open'});
    shadow.innerHTML = `
      <style>
        :host { all: initial; position: fixed; z-index: 2147483647;
                display: none; }
        .card { font: 13px system-ui, sans-serif; background: #fff;
                color: #202124; border: 1px solid #dadce0; border-radius: 8px;
                box-shadow: 0 2px 8px rgba(0,0,0,.2); padding: 6px;
                display: flex; gap: 4px; }
        @media (prefers-color-scheme: dark) {
          .card { background: #2d2e30; color: #e8eaed; border-color: #5f6368; }
        }
        button { font: inherit; color: inherit; background: none;
                 border: 0; border-radius: 4px; padding: 4px 8px;
                 cursor: pointer; }
        button:hover, button:focus-visible { background: rgba(128,128,128,.2); }
      </style>
      <div class="card" role="toolbar" aria-label="AWS ARN">
        <button data-action="open">Open in console</button>
        <button data-action="copy">Copy</button>
        <button data-action="off" title="Stop underlining ARNs on this site">Off on this site</button>
      </div>`;
    shadow.addEventListener('click', async (event) => {
      const action = event.target.closest('button')?.dataset.action;
      if (action === 'open') {
        chrome.runtime.sendMessage({type: 'open', arn: cardArn});
      } else if (action === 'copy') {
        await navigator.clipboard.writeText(cardArn);
      } else if (action === 'off') {
        chrome.runtime.sendMessage({type: 'disableHost', host: location.hostname});
        for (const e of document.querySelectorAll(TAG)) {
          e.replaceWith(document.createTextNode(e.textContent));
        }
        observer.disconnect();
      }
      hideCard();
    });
    host.addEventListener('mouseenter', () => clearTimeout(hideTimer));
    host.addEventListener('mouseleave', scheduleHide);
    document.documentElement.append(host);
    return host;
  }

  function showCard(element) {
    card = card || makeCard();
    clearTimeout(hideTimer);
    cardArn = element.dataset.arn;
    const rect = element.getBoundingClientRect();
    card.style.left = `${Math.max(0, rect.left)}px`;
    card.style.top = `${rect.bottom + 4}px`;
    card.style.display = 'block';
  }
  function hideCard() {
    if (card) {
      card.style.display = 'none';
    }
  }
  function scheduleHide() {
    clearTimeout(hideTimer);
    hideTimer = setTimeout(hideCard, 300);
  }

  document.addEventListener('mouseover', (event) => {
    const element = event.target.closest?.(TAG);
    if (element) {
      showCard(element);
    }
  }, true);
  document.addEventListener('mouseout', (event) => {
    if (event.target.closest?.(TAG)) {
      scheduleHide();
    }
  }, true);

  const observer = new MutationObserver((records) => {
    for (const record of records) {
      if (record.type === 'characterData') {
        collect(record.target);
      }
      for (const node of record.addedNodes) {
        if (node.nodeName !== 'BHAHMA-ARN' && node.nodeName !== 'BHAHMA-ARN-CARD') {
          scan(node);
        }
      }
    }
    schedule();
  });
  observer.observe(document.documentElement,
                   {childList: true, subtree: true, characterData: true});
  scan(document.body || document.documentElement);
  schedule();
})();
