// Copyright 2026 The Bhahma Authors.

// bhahma://settings/aws (CONT-R7, GUARD-R1, GUARD-R3 AC2).

import {getRequiredElement} from 'chrome://resources/js/util.js';

import type {EnvRule, Profile, State} from './aws_settings.mojom-webui.js';
import {PageHandler} from './aws_settings.mojom-webui.js';

const handler = PageHandler.getRemote();

function query<T extends Element>(root: ParentNode, selector: string): T {
  const element = root.querySelector<T>(selector);
  if (!element) {
    throw new Error(`Missing ${selector}`);
  }
  return element;
}

function clone(templateId: string): HTMLLIElement {
  const template = getRequiredElement<HTMLTemplateElement>(templateId);
  const fragment = template.content.cloneNode(true) as DocumentFragment;
  return query<HTMLLIElement>(fragment, 'li');
}

function apply(promise: Promise<{state: State}>) {
  promise.then(({state}) => render(state));
}

function renderProfile(profile: Profile, colors: string[]): HTMLLIElement {
  const row = clone('profile-template');
  row.dataset['profile'] = profile.name;
  const hasContainer = profile.containerId !== '';
  if (hasContainer) {
    row.dataset['container'] = profile.containerId;
  }
  query<HTMLElement>(row, '.band').style.background = profile.band;
  query<HTMLElement>(row, '.name').textContent = profile.name;
  query<HTMLElement>(row, '.details').textContent =
      [profile.accountId, profile.role, profile.region]
          .filter(part => part !== '')
          .join(' · ');
  const env = query<HTMLElement>(row, '.env');
  env.textContent = profile.env;
  env.classList.add(`env-${profile.env}`);
  query<HTMLElement>(row, '.none').hidden = hasContainer;
  query<HTMLElement>(row, '.static').hidden = profile.canSignIn;

  // CONT-R6 AC3: the name tabs show; blank uses the account name the console
  // showed, else the profile.
  const nameInput = query<HTMLInputElement>(row, '.container-name');
  nameInput.value = profile.containerName;
  nameInput.placeholder = profile.accountName || profile.name;
  nameInput.disabled = !hasContainer;
  nameInput.setAttribute('aria-label', `Tab name for ${profile.name}`);
  nameInput.addEventListener('change', () => {
    apply(handler.setName(profile.containerId, nameInput.value));
  });

  const select = query<HTMLSelectElement>(row, '.color');
  for (const name of ['', ...colors]) {
    const option = document.createElement('option');
    option.value = name;
    option.textContent =
        name === '' ? loadTimeString('autoColor') : name;
    select.appendChild(option);
  }
  select.value = profile.color;
  select.disabled = !hasContainer;
  select.addEventListener('change', () => {
    apply(handler.setColor(profile.containerId, select.value));
  });

  const signIn = query<HTMLButtonElement>(row, '.sign-in');
  signIn.hidden = !profile.canSignIn;
  signIn.addEventListener('click', () => handler.signIn(profile.name));
  query<HTMLButtonElement>(row, '.open').addEventListener('click', () => {
    apply(handler.openTab(profile.name));
  });
  const clear = query<HTMLButtonElement>(row, '.clear');
  clear.hidden = !hasContainer;
  clear.addEventListener('click', () => {
    apply(handler.clearData(profile.containerId));
  });
  const remove = query<HTMLButtonElement>(row, '.delete');
  remove.hidden = !hasContainer;
  remove.addEventListener('click', () => {
    if (window.confirm(loadTimeString('confirmDelete'))) {
      apply(handler.deleteContainer(profile.containerId));
    }
  });
  return row;
}

function renderRule(rule: EnvRule): HTMLLIElement {
  const row = clone('rule-template');
  query<HTMLInputElement>(row, '.pattern').value = rule.pattern;
  query<HTMLSelectElement>(row, '.rule-env').value =
      rule.env === 'unknown' ? 'prod' : rule.env;
  query<HTMLElement>(row, '.invalid').hidden = rule.valid;
  query<HTMLButtonElement>(row, '.remove').addEventListener('click', () => {
    row.remove();
  });
  return row;
}

function readRules(): EnvRule[] {
  const rules: EnvRule[] = [];
  for (const row of getRequiredElement('rules').querySelectorAll('li')) {
    const pattern = query<HTMLInputElement>(row, '.pattern').value.trim();
    if (pattern !== '') {
      rules.push({
        pattern,
        env: query<HTMLSelectElement>(row, '.rule-env').value,
        valid: true,
      });
    }
  }
  return rules;
}

// Strings the script needs, from data-* attributes the page's $i18n fills.
function loadTimeString(id: string): string {
  return document.body.dataset[id] ?? id;
}

function render(state: State) {
  getRequiredElement('off').hidden = state.awsMode;
  getRequiredElement('on').hidden = !state.awsMode;
  getRequiredElement('config-path').textContent = state.configPath;

  const profiles = getRequiredElement('profiles');
  profiles.replaceChildren(
      ...state.profiles.map(profile => renderProfile(profile, state.colors)));
  getRequiredElement('no-profiles').hidden = state.profiles.length > 0;

  const orphans = getRequiredElement('orphans');
  orphans.replaceChildren(...state.orphans.map(orphan => {
    const row = document.createElement('li');
    row.className = 'item';
    row.dataset['container'] = orphan.containerId;
    const name = document.createElement('span');
    name.className = 'text name';
    name.textContent = orphan.profile;
    const remove = document.createElement('button');
    remove.className = 'delete danger';
    remove.textContent = loadTimeString('deleteContainer');
    remove.addEventListener('click', () => {
      apply(handler.deleteContainer(orphan.containerId));
    });
    row.append(name, remove);
    return row;
  }));
  getRequiredElement('orphans-section').hidden = state.orphans.length === 0;

  getRequiredElement('rules').replaceChildren(...state.rules.map(renderRule));

  const diagnostics = getRequiredElement('diagnostics');
  diagnostics.replaceChildren(...state.diagnostics.map(text => {
    const item = document.createElement('li');
    item.textContent = text;
    return item;
  }));
  getRequiredElement('no-diagnostics').hidden = state.diagnostics.length > 0;
  document.body.dataset['ready'] = 'true';
}

getRequiredElement('add-rule').addEventListener('click', () => {
  getRequiredElement('rules').appendChild(
      renderRule({pattern: '', env: 'prod', valid: true}));
});
getRequiredElement('save-rules').addEventListener('click', () => {
  apply(handler.setEnvRules(readRules()));
});

apply(handler.getState());
