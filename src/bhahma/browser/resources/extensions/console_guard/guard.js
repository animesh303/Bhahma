// Copyright 2026 The Bhahma Authors.
//
// Console guard content script (GUARD-R3), on AWS console hosts only. In a
// container tab of a prod profile it watches for confirmation dialogs whose
// confirm button reads Delete, Terminate, Stop, Detach, Remove, Purge,
// Disable, Deregister or Revoke. It adds a banner naming the account, profile
// and region, and keeps those buttons disabled until the user types the
// confirm phrase (the account alias if known, else the profile name).
//
// Fails open (AC2): every step is wrapped, errors and dialogs it cannot make
// sense of are reported to the service worker as local diagnostics, and the
// page keeps working. Outside prod tabs it only asks for the context once.
//
// The selectors and the label pattern are kept here at the top so they are
// easy to update when the console's markup changes.

(() => {
  if (window.__bhahmaConsoleGuard) {
    return;
  }
  window.__bhahmaConsoleGuard = true;

  const DIALOG_SELECTOR = '[role=dialog], [role=alertdialog], dialog';
  const BUTTON_SELECTOR =
      'button, input[type=submit], input[type=button], [role=button]';
  const HEADING_SELECTOR = 'h1, h2, h3, [role=heading]';
  // A confirm button's label starts with one of these words.
  const DESTRUCTIVE_LABEL =
      /^(delete|terminate|stop|detach|remove|purge|disable|deregister|revoke)\b/i;
  // A dialog whose title says this but has no such button is reported.
  const DESTRUCTIVE_TITLE =
      /\b(delete|terminate|stop|detach|remove|purge|disable|deregister|revoke)\b/i;
  const REGION_IN_HOST = /^([a-z]{2}(?:-gov)?-[a-z]+-\d+)\.console\./;
  const HOST_TAG = 'bhahma-console-guard';

  const root = document.documentElement;
  const reported = new WeakSet();   // Dialogs already reported.
  const dialogs = new WeakMap();    // Dialog -> state.
  const buttons = new WeakMap();    // Guarded button -> state.

  function report(message) {
    try {
      chrome.runtime.sendMessage({type: 'diag', message: String(message)})
          .catch(() => {});
    } catch (e) {
    }
  }

  function labelOf(element) {
    return (element.value || element.textContent ||
            element.getAttribute('aria-label') || '')
        .replace(/\s+/g, ' ')
        .trim();
  }

  function regionOfPage(fallback) {
    try {
      const param = new URLSearchParams(location.search).get('region');
      if (param && /^[a-z0-9-]{1,32}$/.test(param)) {
        return param;
      }
      const match = REGION_IN_HOST.exec(location.hostname);
      if (match) {
        return match[1];
      }
    } catch (e) {
    }
    return fallback || 'unknown';
  }

  function setLocked(state, locked) {
    state.locked = locked;
    for (const button of state.buttons) {
      if (locked) {
        if (!button.hasAttribute('data-bhahma-guard-locked')) {
          button.setAttribute('data-bhahma-guard-locked', '');
          button.setAttribute('data-bhahma-guard-was-disabled',
                              button.disabled ? '1' : '0');
        }
        // Only write what changes: every write is a mutation the observer
        // would see again.
        if ('disabled' in button && !button.disabled) {
          button.disabled = true;
        }
        if (button.getAttribute('aria-disabled') !== 'true') {
          button.setAttribute('aria-disabled', 'true');
        }
      } else if (button.hasAttribute('data-bhahma-guard-locked')) {
        const was = button.getAttribute('data-bhahma-guard-was-disabled');
        button.removeAttribute('data-bhahma-guard-locked');
        button.removeAttribute('data-bhahma-guard-was-disabled');
        if ('disabled' in button) {
          button.disabled = was === '1';
        }
        button.removeAttribute('aria-disabled');
      }
    }
  }

  function makeBanner(context, state) {
    const host = document.createElement(HOST_TAG);
    const shadow = host.attachShadow({mode: 'open'});
    const style = document.createElement('style');
    style.textContent = `
      :host { all: initial; display: block; }
      .banner { display: block; margin: 0 0 12px; padding: 10px 12px;
        border: 2px solid #b3261e; border-radius: 6px; background: #fdecea;
        color: #410e0b; font: 14px/1.4 system-ui, sans-serif; }
      .title { font-weight: 600; }
      code { font: 13px ui-monospace, monospace; background: #fff;
        padding: 0 3px; border-radius: 3px; }
      input { margin-top: 6px; width: 100%; box-sizing: border-box;
        font: 14px ui-monospace, monospace; padding: 4px 6px; }`;
    const banner = document.createElement('div');
    banner.className = 'banner';
    banner.setAttribute('role', 'alert');

    const title = document.createElement('div');
    title.className = 'title';
    const account = context.accountAlias ?
        `${context.accountAlias} (${context.accountId || 'unknown ID'})` :
        (context.accountId || 'unknown');
    title.textContent = `Production account ${account}`;

    const details = document.createElement('div');
    details.className = 'details';
    details.textContent = `Profile ${context.profile || 'unknown'} · ` +
        `Region ${regionOfPage(context.region)}`;

    const prompt = document.createElement('label');
    prompt.append('Type ');
    const phrase = document.createElement('code');
    phrase.textContent = context.phrase;
    prompt.append(phrase, ' to enable ' +
        [...state.buttons].map(labelOf).join(', ') + '.');

    const input = document.createElement('input');
    input.type = 'text';
    input.autocomplete = 'off';
    input.spellcheck = false;
    input.setAttribute('aria-label', `Type ${context.phrase} to confirm`);
    input.addEventListener('input', () => {
      try {
        setLocked(state, input.value.trim() !== context.phrase);
      } catch (e) {
        report('unlock failed: ' + e);
      }
    });
    prompt.append(input);

    banner.append(title, details, prompt);
    shadow.append(style, banner);
    // Keys typed here must not reach the console's own shortcuts or submit
    // its dialog.
    for (const type of ['keydown', 'keyup', 'keypress']) {
      host.addEventListener(type, e => e.stopPropagation());
    }
    state.input = input;
    return host;
  }

  function guard(dialog, matched, context) {
    let state = dialogs.get(dialog);
    if (!state) {
      state = {locked: true, buttons: new Set(), input: null};
      dialogs.set(dialog, state);
    }
    let added = false;
    for (const button of matched) {
      if (!state.buttons.has(button)) {
        state.buttons.add(button);
        buttons.set(button, state);
        added = true;
      }
    }
    if (!dialog.querySelector(HOST_TAG)) {
      dialog.prepend(makeBanner(context, state));
      added = true;
    }
    if (added || state.locked) {
      setLocked(state, state.locked);
    }
  }

  function scan(context) {
    for (const dialog of document.querySelectorAll(DIALOG_SELECTOR)) {
      try {
        const matched = [...dialog.querySelectorAll(BUTTON_SELECTOR)].filter(
            b => !b.closest(HOST_TAG) && DESTRUCTIVE_LABEL.test(labelOf(b)));
        if (matched.length) {
          guard(dialog, matched, context);
          continue;
        }
        if (dialogs.has(dialog) || reported.has(dialog)) {
          continue;
        }
        const heading = dialog.getAttribute('aria-label') ||
            labelOf(dialog.querySelector(HEADING_SELECTOR) || dialog);
        if (DESTRUCTIVE_TITLE.test(heading.slice(0, 200)) &&
            dialog.querySelector(BUTTON_SELECTOR)) {
          reported.add(dialog);
          report('destructive dialog without a recognised confirm button: "' +
                 heading.slice(0, 80) + '"');
        }
      } catch (e) {
        report('scan failed: ' + e);
      }
    }
  }

  // Clicks, Enter and form submits on a locked button are stopped before the
  // console's own handlers, even if the console re-enables the button.
  function lockedButtonIn(event) {
    for (const node of event.composedPath()) {
      const state = node instanceof Element ? buttons.get(node) : undefined;
      if (state) {
        return state.locked ? state : null;
      }
    }
    return null;
  }

  function block(event) {
    try {
      let state = lockedButtonIn(event);
      if (!state && event.type === 'submit' && event.submitter) {
        const s = buttons.get(event.submitter);
        state = s && s.locked ? s : null;
      }
      if (event.type === 'keydown' && event.key !== 'Enter' &&
          event.key !== ' ') {
        return;
      }
      if (state) {
        event.preventDefault();
        event.stopImmediatePropagation();
        if (state.input) {
          state.input.focus();
        }
      }
    } catch (e) {
      report('block failed: ' + e);
    }
  }

  function start(context) {
    let scheduled = false;
    const observer = new MutationObserver(() => {
      if (!scheduled) {
        scheduled = true;
        setTimeout(() => {
          scheduled = false;
          scan(context);
        }, 0);
      }
    });
    observer.observe(root, {
      childList: true,
      subtree: true,
      attributes: true,
      attributeFilter: ['disabled', 'role', 'aria-disabled'],
    });
    for (const type of ['click', 'submit', 'keydown']) {
      window.addEventListener(type, block, true);
    }
    scan(context);
  }

  chrome.runtime.sendMessage({type: 'context'}).then(context => {
    if (!context || context.env !== 'prod' || !context.phrase) {
      root.dataset.bhahmaGuard = 'off';
      return;
    }
    try {
      start(context);
      root.dataset.bhahmaGuard = 'on';
    } catch (e) {
      root.dataset.bhahmaGuard = 'off';
      report('start failed: ' + e);
    }
  }, e => {
    root.dataset.bhahmaGuard = 'off';
    report('no context: ' + e);
  });
})();
