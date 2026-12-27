// Zyper's answers to the common questions. Each one is short and links to the
// README or guide section that says it in full; keep them in step with them.

const R = "https://github.com/tarikbc/ZyperOS#";
const G = "https://github.com/tarikbc/ZyperOS/blob/main/docs/guide.md#";

export const LINKS = {
  title: "ZyperOS links",
  url: "https://zyperos.com",
  releases: "https://github.com/tarikbc/ZyperOS/releases/latest",
  text:
    "**Website:** https://zyperos.com\n" +
    "**Download:** https://github.com/tarikbc/ZyperOS/releases/latest\n" +
    "**Bugs and ideas:** https://zyperos.com/board\n" +
    "**Code:** https://github.com/tarikbc/ZyperOS\n" +
    "**Guide:** https://github.com/tarikbc/ZyperOS/blob/main/docs/guide.md\n" +
    "**Discord:** https://discord.gg/Ust8sE22Tm",
};

export const ANSWERS = {
  install: {
    title: "Installing ZyperOS",
    url: R + "install-in-three-steps",
    text:
      "1. **Download ZyperOS Installer** for macOS, Windows or Linux from https://github.com/tarikbc/ZyperOS/releases/latest\n" +
      "2. **Write the card.** Put the microSD card in the computer. The installer asks one thing at a time: your handheld, the card, then **Erase and install**, then the board (R36S family) or the screen panel (BatleXP G350, Anbernic RG35XX SP). It deletes everything on the card, so use a spare one or copy your games and saves first.\n" +
      "3. **Play.** Put the card in the handheld and turn it on. With two card slots, it goes in **TF1-OS** or **TF1/INT**. The first start sets the card up in about a minute, then shows you each button. Add your games after that.\n\n" +
      "The TrimUI handhelds need the installer: it adds the closed files their graphics need. On the R36S, the board's name is printed under its back cover, and clone boards have a list of their own, **Clone boards**. If the screen stays black, pick another board or panel and install again.\n\n" +
      "Each handheld has its own page, with its steps: https://zyperos.com/handhelds/",
  },
  bios: {
    title: "BIOS files",
    url: G + "bios-files",
    text:
      "BIOS files go **loose in `Bios/`** on the card, not in a folder per system. ZyperOS ships none.\n\n" +
      "• **PlayStation:** `scph5501.bin`\n" +
      "• **TurboGrafx-CD:** `syscard3.pce`\n" +
      "• **Sega CD:** `bios_CD_U.bin`, plus `bios_CD_E.bin` or `bios_CD_J.bin` for European or Japanese discs\n" +
      "• **Neo Geo CD:** `Bios/neocd/neocd.bin`\n" +
      "• **Dreamcast, NAOMI, Atomiswave:** in `Bios/dc/`: `dc_boot.bin`, `naomi.zip`, `awbios.zip`\n" +
      "• **3DO:** `panafz10.bin` · **Lynx:** `lynxboot.img`\n" +
      "• Game Boy Advance and Atari 7800 run without theirs.\n\n" +
      "The guide's Supported systems list has every system.",
  },
  wifi: {
    title: "Wi-Fi on your handheld",
    url: R + "the-handhelds",
    text:
      "**Built in:** the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S, the Anbernic RG35XX SP, the R36S Plus, the R36XX and the R36 Ultra. Join a network in **MENU > Connections > Wi-Fi**. A few other R36S boards, such as the V22, have a Wi-Fi chip too.\n\n" +
      "**With a USB Wi-Fi adapter:** the GKD Pixel 2, the BatleXP G350, the Powkiddy RGB20S, the R36H and most R36S boards. It gives them box art, RetroAchievements, System Update and Wi-Fi File Transfer. Most Realtek, MediaTek, Ralink and Atheros adapters work, like the **TP-Link TL-WN725N**; the guide lists the chips.\n" +
      "• **Pixel 2:** the adapter goes in its USB-C port, on a USB-C adapter. When the shelf asks **What did you plug in?**, choose **USB Accessory**, or set **MENU > Connections > USB Accessories** to **Automatic**.\n" +
      "• **R36S:** the adapter goes in its OTG port, on a USB-C to USB-A adapter.\n\n" +
      "No adapter? **USB File Transfer** moves games over the USB cable instead, and no network around? Wi-Fi File Transfer makes the handheld its own hotspot, if its Wi-Fi can make one.",
  },
  transfer: {
    title: "Adding games",
    url: G + "adding-games-over-wi-fi",
    text:
      "**Over Wi-Fi:** join a network in **MENU > Connections > Wi-Fi**, open **Wi-Fi File Transfer** there, then open `http://zyperos.local` (or the address it shows) in a browser and type the PIN.\n" +
      "**Over the USB cable:** plug the handheld into a Mac, Linux or Windows 11 computer, choose **File Transfer** when it asks, then open the address it shows in a browser and type the PIN. On the R36S, open **MENU > Connections > USB File Transfer** first, then plug the cable in. `http://zyperos.local` works too, but Windows may not open it over the cable: use the address there.\n\n" +
      "Drag games into their console's folder, albums into `Music`, books into `Audiobooks` and films into `Videos`. They're on the shelf when you leave the screen. A card with no games shows both ways on its home.\n\n" +
      "**Your computer didn't connect?** Unplug the cable and plug it back in: it can take a few tries. A USB-A to USB-C cable, with USB-A at the computer, connects every time.\n\n" +
      "**Card in a card reader on Windows?** ZYPEROS is the large exFAT drive. If Windows asks to format a drive, choose **Cancel**: that's ZyperOS's system. No drive letter? Disk Management, right-click ZYPEROS, **Change Drive Letter and Paths**, **Add**.\n\n" +
      "**Page won't open?** Look at the handheld: until a browser opens the page it ticks off **Cable**, **Address** and **Browser**, and the step that waits says what to do. Turn off any VPN or proxy on the computer.",
  },
  portmaster: {
    title: "PortMaster",
    url: G + "portmaster",
    text:
      "On the **Ports** shelf, open **PortMaster** and press **Install**. It downloads the official PortMaster app over Wi-Fi (about 24 MB).\n\n" +
      "Its first start unpacks and downloads its catalog, which takes a few minutes. Pick the ports you want; they're on the Ports shelf when you leave. Many ports of commercial games need files from a copy you own, and PortMaster says which and where.\n\n" +
      "**MENU** over any port opens the in-game menu: Continue, Controls, Quit.",
  },
  update: {
    title: "Updating ZyperOS",
    url: G + "system-update",
    text:
      "**MENU > System Update** gets new versions over Wi-Fi. **A** downloads, checks and installs it, and **Restart Now** starts it. It needs 25% battery or the charger.\n\n" +
      "No Wi-Fi? **Update ZyperOS** on the File Transfer page installs it over the USB cable.\n\n" +
      "A new version starts on trial, and goes back to the one before by itself if it doesn't start. **Y** rolls back one version by hand.",
  },
  logs: {
    title: "Sending your logs",
    url: G + "sending-the-logs",
    text:
      "**A new bug, with Wi-Fi on:** open **MENU > About > Report a Bug** and scan the code with your phone. Your logs go with the report.\n\n" +
      "**A bug that is on the Board already:** open **Wi-Fi File Transfer** in **MENU > Connections** (or **USB File Transfer** with the cable in), open its address in a browser and click **Download logs**. Add that file on the bug's page, under **Logs**.\n\n" +
      "**No Wi-Fi, or a black screen?** Turn the handheld off and put its card in a computer. Make a .zip of the `logs` folder and add it on the bug's page. It is in `.userdata`, a hidden folder (on a Mac, Cmd+Shift+. shows it), under your handheld's name:\n" +
      "• `pixel2`: GKD Pixel 2\n" +
      "• `brick`: TrimUI Brick and Brick Pro\n" +
      "• `smartpro`: Smart Pro · `smartpros`: Smart Pro S\n" +
      "• `r36s`: the R36S family and the RGB20S\n" +
      "• `g350`: BatleXP G350 · `rg35xxsp`: Anbernic RG35XX SP\n\n" +
      "Please add logs on the Board, not in a chat here: https://zyperos.com/board",
  },
  controls: {
    title: "Getting around",
    url: G + "controls-and-menus",
    text:
      "• **MENU** in a game opens the in-game menu: save, load, Controls and more. **X** there quits.\n" +
      "• **A** continues a game, **Y** starts it from the beginning, **X** on the shelf opens its details.\n" +
      "• **SELECT + R1 / L1** quick save and load, **SELECT + R2 / L2** faster and slower.\n" +
      "• **MENU + START**, held a second, takes you home from anything.\n" +
      "• **POWER** saves and turns off; the next start puts you back in the game.\n\n" +
      "**Controls** in the in-game menu lists every button for the game you're playing. On the R36S, **FN** is MENU.",
  },
};
