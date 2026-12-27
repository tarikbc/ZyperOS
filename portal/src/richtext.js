// A person's text on a page (public/board/richtext.js draws it, here and for
// Preview in the browser), and the buttons over a field that takes one.
import { html, raw } from "./http.js";
import { draw, plain } from "../public/board/richtext.js";
import { ASSET_V } from "./gen/assets.js";
import { px } from "./pages/pixel.js";
import { tr, tk } from "./i18n.js";

export { plain };
export const rich = (text, cls = "", o) => html`<div class="${cls ? cls + " rich" : "rich"}">${raw(draw(text, o))}</div>`;

// Bold, List, Steps, Link, Code and Preview for the field with this id. They
// need the page's script, so it shows them; without it the marks are typed
const MARKS = [["bold", tk("Bold")], ["list", tk("List")], ["steps", tk("Steps")], ["link", tk("Add a link")], ["code", tk("Mark as code")]];
export const formatBar = id => html`<div class="fmt" data-fmt="${id}" data-draw="${"/board/richtext.js?v=" + ASSET_V.rich}" role="group" aria-label="${tr("Format the text")}" hidden>${MARKS.map(([k, words]) => html`<button type="button" class="iconbtn" data-mark="${k}" aria-label="${tr(words)}" title="${tr(words)}">${px(k)}</button>`)}<button type="button" class="btn quiet small" data-preview aria-pressed="false" aria-controls="${id + "-shown"}">${tr("Preview")}</button></div>`;
// Where Preview shows the text, after the field
export const previewBox = id => html`<div class="rich shown" id="${id + "-shown"}" role="region" aria-label="${tr("Preview")}" hidden></div>`;
