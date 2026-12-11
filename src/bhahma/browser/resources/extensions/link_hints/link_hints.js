// Copyright 2026 The Bhahma Authors.
//
// Keyboard link hints (NAV-R9). F (no modifiers, focus not in a text field)
// labels every visible clickable element with a short letter sequence; typing
// a label clicks it (Shift+label opens links in a new tab). Esc or any other
// key cancels. The page never sees the keys while hints are showing.
(() => {
  if (window.__bhahmaLinkHints) {
    return;
  }
  window.__bhahmaLinkHints = true;

  const LETTERS = 'asdfghjklqwertyuiopzxcvbnm';
  const CLICKABLE = [
    'a[href]', 'button', 'input:not([type=hidden])', 'select', 'textarea',
    'summary', '[role=button]', '[role=link]', '[role=checkbox]',
    '[role=tab]', '[role=menuitem]', '[onclick]', '[tabindex]:not([tabindex="-1"])',
    '[contenteditable=""]', '[contenteditable=true]',
  ].join(',');

  let overlay = null;
  let hints = [];  // [{label, element, badge}]
  let typed = '';

  function editableFocused() {
    const e = document.activeElement;
    if (!e) {
      return false;
    }
    if (e.isContentEditable) {
      return true;
    }
    if (e.tagName === 'TEXTAREA' || e.tagName === 'SELECT') {
      return true;
    }
    if (e.tagName === 'INPUT') {
      const nonText = ['button', 'checkbox', 'radio', 'submit', 'reset',
                       'image', 'file', 'color', 'range'];
      return !nonText.includes((e.type || 'text').toLowerCase());
    }
    return false;
  }

  function visibleRect(element) {
    const rects = element.getClientRects();
    for (const rect of rects) {
      if (rect.width < 1 || rect.height < 1 || rect.bottom < 0 ||
          rect.right < 0 || rect.top > innerHeight || rect.left > innerWidth) {
        continue;
      }
      const style = getComputedStyle(element);
      if (style.visibility === 'hidden' || style.opacity === '0') {
        return null;
      }
      // Covered by something else (a modal, a sticky header)?
      const x = Math.min(Math.max(rect.left + 2, 0), innerWidth - 1);
      const y = Math.min(Math.max(rect.top + 2, 0), innerHeight - 1);
      const top = document.elementFromPoint(x, y);
      if (top && top !== element && !element.contains(top) &&
          !top.contains(element)) {
        continue;
      }
      return rect;
    }
    return null;
  }

  // Labels of equal length, so no label is a prefix of another.
  function labels(count) {
    let length = 1;
    while (LETTERS.length ** length < count) {
      length++;
    }
    const out = [];
    for (let i = 0; i < count; i++) {
      let label = '';
      let n = i;
      for (let j = 0; j < length; j++) {
        label = LETTERS[n % LETTERS.length] + label;
        n = Math.floor(n / LETTERS.length);
      }
      out.push(label);
    }
    return out;
  }

  function show() {
    const targets = [];
    for (const element of document.querySelectorAll(CLICKABLE)) {
      const rect = visibleRect(element);
      if (rect) {
        targets.push({element, rect});
      }
    }
    if (!targets.length) {
      return false;
    }
    const host = document.createElement('bhahma-link-hints');
    const shadow = host.attachShadow({mode: 'open'});
    shadow.innerHTML = `<style>
      :host { all: initial; position: fixed; inset: 0; z-index: 2147483647;
              pointer-events: none; }
      span { position: fixed; font: bold 11px/1 ui-monospace, monospace;
             text-transform: uppercase; background: #fde293; color: #202124;
             border: 1px solid #c09b00; border-radius: 3px; padding: 2px 3px; }
      span.dim { opacity: .3; }
    </style>`;
    const names = labels(targets.length);
    hints = targets.map(({element, rect}, i) => {
      const badge = document.createElement('span');
      badge.textContent = names[i];
      badge.style.left = `${Math.max(0, rect.left)}px`;
      badge.style.top = `${Math.max(0, rect.top)}px`;
      shadow.append(badge);
      return {label: names[i], element, badge};
    });
    document.documentElement.append(host);
    overlay = host;
    typed = '';
    document.documentElement.dataset.bhahmaHints = String(hints.length);
    return true;
  }

  function hide() {
    overlay?.remove();
    overlay = null;
    hints = [];
    typed = '';
    delete document.documentElement.dataset.bhahmaHints;
  }

  function activate(element, newTab) {
    if (element.tagName === 'A' && newTab) {
      window.open(element.href, '_blank', 'noopener');
      return;
    }
    const tag = element.tagName;
    if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT' ||
        element.isContentEditable) {
      element.focus();
      if (!['button', 'checkbox', 'radio', 'submit', 'reset']
              .includes((element.type || '').toLowerCase())) {
        return;
      }
    }
    element.click();
  }

  window.addEventListener('keydown', (event) => {
    if (!overlay) {
      if (event.key === 'f' || event.key === 'F') {
        if (event.ctrlKey || event.altKey || event.metaKey ||
            event.isComposing || editableFocused()) {
          return;
        }
        if (show()) {
          event.preventDefault();
          event.stopImmediatePropagation();
        }
      }
      return;
    }
    event.preventDefault();
    event.stopImmediatePropagation();
    const key = event.key.toLowerCase();
    if (event.key === 'Escape' || key.length !== 1 || !LETTERS.includes(key)) {
      hide();
      return;
    }
    typed += key;
    const matching = hints.filter(h => h.label.startsWith(typed));
    if (!matching.length) {
      hide();
      return;
    }
    if (matching.length === 1 && matching[0].label === typed) {
      const {element} = matching[0];
      hide();
      activate(element, event.shiftKey);
      return;
    }
    for (const h of hints) {
      h.badge.classList.toggle('dim', !h.label.startsWith(typed));
    }
  }, true);
  // Swallow the keyup/keypress of keys used by hints.
  for (const type of ['keypress', 'keyup']) {
    window.addEventListener(type, (event) => {
      if (overlay) {
        event.preventDefault();
        event.stopImmediatePropagation();
      }
    }, true);
  }
  addEventListener('scroll', () => overlay && hide(), true);
  addEventListener('resize', () => overlay && hide());
})();
