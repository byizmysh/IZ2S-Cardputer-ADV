import { languages, translations } from "./translations.mjs";

const storageKey = "iz2s-adv-language";
const parameters = new WeakMap();
let language = "en";

function format(template, values) {
  return template.replace(/\{(\w+)\}/g, (_, name) => {
    const value = values?.[name];
    return typeof value === "function" ? value() : value ?? "";
  });
}

function render(element) {
  const template = translations[language][element.dataset.i18n];
  const parts = new Map(Array.from(element.children, child => [child.dataset.part, child]));
  if (!parts.size) {
    element.textContent = format(template, parameters.get(element));
    return;
  }
  element.replaceChildren(...template.split(/(\{\w+\})/).map(piece =>
    parts.get(piece.slice(1, -1)) ?? piece));
}

export function setMessage(element, key, values) {
  if (!key) {
    delete element.dataset.i18n;
    parameters.delete(element);
    element.textContent = "";
    return;
  }
  element.dataset.i18n = key;
  parameters.set(element, values);
  render(element);
}

export function translate(key) {
  return translations[language][key];
}

export function displayError(key, values, diagnostic) {
  return Object.assign(new Error(diagnostic || format(translations.en[key], values)), {
    uiKey: key,
    uiValues: values,
  });
}

export function initLanguage() {
  const picker = document.getElementById("language-switch");
  const button = picker.querySelector("summary");
  const options = document.getElementById("language-options");
  const current = document.getElementById("current-language");

  function select(code) {
    language = code;
    document.documentElement.lang = code;
    document.title = translate("pageTitle");
    current.lang = code;
    current.textContent = languages[code];
    document.querySelectorAll("[data-i18n]").forEach(render);
    options.setAttribute("aria-label", translate("language"));
    options.querySelectorAll("button").forEach(option => {
      option.setAttribute("aria-pressed", String(option.lang === code));
    });
  }

  for (const [code, name] of Object.entries(languages)) {
    const option = document.createElement("button");
    option.type = "button";
    option.lang = code;
    option.textContent = name;
    option.addEventListener("click", () => {
      select(code);
      try { localStorage.setItem(storageKey, code); } catch { /* Storage can be disabled. */ }
      picker.open = false;
      button.focus();
    });
    options.append(option);
  }

  picker.addEventListener("keydown", event => {
    if (event.key === "Escape" && picker.open) {
      event.preventDefault();
      picker.open = false;
      button.focus();
    }
  });
  document.addEventListener("pointerdown", event => {
    if (!picker.contains(event.target)) picker.open = false;
  });
  picker.addEventListener("focusout", event => {
    if (event.relatedTarget && !picker.contains(event.relatedTarget)) picker.open = false;
  });

  let saved;
  try { saved = localStorage.getItem(storageKey); } catch { /* Storage can be disabled. */ }
  select(Object.prototype.hasOwnProperty.call(languages, saved) ? saved : "en");
}
