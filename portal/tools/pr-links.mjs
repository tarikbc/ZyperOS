// The "Board item" check of a pull request (.github/workflows/pr-body.yml), and
// the question before the comment that points to the Board (pr-board.yml).
//   BODY=... node portal/tools/pr-links.mjs          says what the text links; never fails
//   BODY=... node portal/tools/pr-links.mjs --needed fails when it links no item
//   BODY=... node portal/tools/pr-links.mjs --linked says nothing; 0 when it links one
import { boardCheck, parseLinks } from "../src/pr-links.js";

const body = process.env.BODY || "", how = process.argv[2] || "";
if (how === "--linked") process.exit(parseLinks(body).length ? 0 : 1);
const { stop, lines } = boardCheck(body, how === "--needed");
console.log(lines.join("\n"));
process.exit(stop ? 1 : 0);
