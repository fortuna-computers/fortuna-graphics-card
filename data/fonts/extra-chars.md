# Terminal characters outside CP437

The built-in fonts are CP437 sheets (256 cells). Full-screen terminal programs
use many characters outside CP437, and today the terminal shows these as the
replacement `?`. This file picks the **128 most useful ones** (4 rows of a 32x8
sheet) to draw on the fortuna font (task 7.7), and maybe on the others later.

Target programs: **Claude Code**, **neovim** (with common plugins, including a
minimap), **tmux**, plus other curses/console programs (htop, btop, mc, fzf,
lazygit, git, systemd, man, Python rich/pip, shell prompts). Every listed
character is one cell wide and missing from fortuna. Cells 0x91 0x92 0x9E 0x9F
of fortuna and ibm hold ã õ Ã Õ instead of CP437's æ Æ ₧ ƒ, which is why æ Æ
are listed here.

| # | Group | Count |
| --- | --- | --- |
| 1 | Latin-1 letters and signs | 23 |
| 2 | Typography | 13 |
| 3 | Box drawing | 22 |
| 4 | Block elements | 24 |
| 5 | Geometric shapes | 10 |
| 6 | Arrows | 6 |
| 7 | Check marks and dingbats | 14 |
| 8 | Technical symbols | 9 |
| 9 | Powerline separators | 7 |
| | **Total** | **128** |

## 1. Latin-1 letters and signs (23)

Accented capitals (Portuguese, Spanish, French) and the most common signs. The
lower-case accented letters are already in CP437, except æ ø.

© U+00A9 · ® U+00AE · × U+00D7 ·
À U+00C0 · Á U+00C1 · Â U+00C2 · È U+00C8 · Ê U+00CA · Ë U+00CB ·
Ì U+00CC · Í U+00CD · Î U+00CE · Ï U+00CF · Ò U+00D2 · Ó U+00D3 ·
Ô U+00D4 · Ù U+00D9 · Ú U+00DA · Û U+00DB · Æ U+00C6 · æ U+00E6 ·
Ø U+00D8 · ø U+00F8

## 2. Typography (13)

| Char | Code point | Used by |
| --- | --- | --- |
| ‘ ’ | U+2018, U+2019 | Claude's answers, man pages, prose (’ is also the apostrophe) |
| “ ” | U+201C, U+201D | Claude's answers, man pages, prose |
| – — | U+2013, U+2014 | Claude's answers, man pages |
| … | U+2026 | Claude Code, truncation in many TUIs |
| ‐ | U+2010 | man pages (groff hyphen) |
| − | U+2212 | man pages (groff minus) |
| € | U+20AC | prose |
| ‹ › | U+2039, U+203A | neovim `listchars` precedes/extends |
| ‾ | U+203E | gitsigns `topdelete` sign |

## 3. Box drawing (22)

CP437 has the light and double lines. These add the rounded corners, the heavy
set and a few extras.

| Char | Code point | Used by |
| --- | --- | --- |
| ╭ ╮ ╯ ╰ | U+256D–U+2570 | Claude Code boxes, neovim floats (`border=rounded`), tmux popups, fzf, lazygit, btop, rich panels |
| ━ ┃ | U+2501, U+2503 | tmux `pane-border-lines heavy`, pip/rich progress bars, gitsigns signs, fzf marker, mini.map scrollbar |
| ┏ ┓ ┗ ┛ | U+250F, U+2513, U+2517, U+251B | tmux heavy borders, rich tables |
| ┣ ┫ ┳ ┻ ╋ | U+2523, U+252B, U+2533, U+253B, U+254B | tmux heavy borders, rich tables |
| ┡ ╇ ┩ | U+2521, U+2547, U+2529 | rich tables (rule under the heavy header) |
| ╸ ╺ | U+2578, U+257A | pip/rich progress bars (head and tail) |
| ┆ | U+2506 | gitsigns `untracked` sign |
| ╱ | U+2571 | diffview filler (`fillchars diff:╱`) |

## 4. Block elements (24)

CP437 has ▀ ▄ █ ▌ ▐ ░ ▒ ▓. These complete the block (U+2580–U+259F). They are
fractions of the cell, so a tool can generate them instead of drawing them.

| Chars | Code points | Used by |
| --- | --- | --- |
| ▁ ▂ ▃ ▅ ▆ ▇ | U+2581–U+2583, U+2585–U+2587 | btop graphs, sparklines |
| ▉ ▊ ▋ ▍ ▎ ▏ | U+2589–U+258B, U+258D–U+258F | progress bars, gitsigns ▎, indent-blankline ▏, Claude Code cursor |
| ▔ ▕ | U+2594, U+2595 | tab bars, borders |
| ▖ ▗ ▘ ▙ ▚ ▛ ▜ ▝ ▞ ▟ | U+2596–U+259F | Claude Code logo (▐▛███▜▌ ▝▜█████▛▘ ▘▘ ▝▝), the minimap (below) |

**Minimap.** mini.map with `encode = MiniMap.gen_encode_symbols.block('2x2')`
uses 16 patterns: the 10 quadrants above plus space ▀ ▄ ▌ ▐ █ from CP437. So
mini.map works with this set. Braille minimaps (minimap.vim with code-minimap,
neominimap.nvim, mini.map's `dot` encodings) are left out. A simulation over
this repo's `src/` needed 44–158 different Braille patterns, depending on the
scale, to cover 99% of the cells, and all 256 at the finest scale.

## 5. Geometric shapes (10)

| Char | Code point | Used by |
| --- | --- | --- |
| ● | U+25CF | Claude Code, `systemctl status`, lazy.nvim, lazygit |
| ◆ | U+25C6 | lists, git graph tools |
| □ | U+25A1 | checkboxes, lists |
| ▪ | U+25AA | bullets, rich |
| ◦ | U+25E6 | nested list bullets |
| ▶ | U+25B6 | lazygit, nvim-tree, folds |
| ▸ ▾ | U+25B8, U+25BE | neovim folds and file trees (closed, open) |
| ◍ | U+25CD | mason.nvim package marks |
| ◯ | U+25EF | lazygit, git graph tools |

## 6. Arrows (6)

CP437 has ← ↑ → ↓ ↔ ↕ (tmux border indicators, Claude Code's token counter).

| Char | Code point | Used by |
| --- | --- | --- |
| ↪ | U+21AA | neovim `showbreak` |
| ↲ | U+21B2 | neovim `listchars eol` |
| ↵ | U+21B5 | `listchars eol`, keymap hints |
| ⇡ ⇣ | U+21E1, U+21E3 | starship prompt (ahead, behind) |
| ➜ | U+279C | oh-my-zsh prompt, which-key, mason, lazy.nvim |

## 7. Check marks and dingbats (14)

| Char | Code point | Used by |
| --- | --- | --- |
| ✓ ✔ | U+2713, U+2714 | Claude Code, mason, test runners, prompts |
| ✗ ✘ | U+2717, U+2718 | Claude Code, oh-my-zsh prompt, test runners |
| ✢ ✳ ✶ ✻ ✽ | U+2722, U+2733, U+2736, U+273B, U+273D | Claude Code spinner (with · from CP437) |
| ❯ | U+276F | Claude Code menus, starship/pure prompts |
| ☐ ☒ | U+2610, U+2612 | Claude Code todo list |
| ⚠ | U+26A0 | Claude Code, diagnostics |
| ★ | U+2605 | ratings, favorites |

## 8. Technical symbols (9)

| Char | Code point | Used by |
| --- | --- | --- |
| ⏺ | U+23FA | Claude Code (tool call and message bullet) |
| ⎿ | U+23BF | Claude Code (tool result connector) |
| ⏵ | U+23F5 | Claude Code (`⏵⏵ accept edits on`) |
| ⏸ | U+23F8 | Claude Code (`⏸ plan mode on`) |
| ∴ | U+2234 | Claude Code (thinking) |
| ⏎ | U+23CE | keymap hints |
| ␣ | U+2423 | neovim `listchars nbsp` |
| ≠ | U+2260 | prose, code |
| λ | U+03BB | prompts, Haskell |

## 9. Powerline separators (7)

Private Use Area code points shared by Powerline-patched and Nerd Fonts. tmux
themes and neovim statuslines (lualine, airline) use them. The separators fill
the whole cell height, so the status bar segments join up.

| Char | Code point | Name |
| --- | --- | --- |
|  | U+E0A0 | branch |
|  | U+E0B0 | right-pointing solid triangle |
|  | U+E0B1 | right-pointing thin angle |
|  | U+E0B2 | left-pointing solid triangle |
|  | U+E0B3 | left-pointing thin angle |
|  | U+E0B4 | right half circle (rounded segment end) |
|  | U+E0B6 | left half circle (rounded segment start) |

## Left out

- **Emoji** (✅ 🚀 ⚡ …): two cells wide and in color. Nerd Font icons (other
  than Powerline): thousands of glyphs. Combining marks: the terminal drops them.
- **Braille** U+2800–U+28FF (256): Braille minimaps, btop/htop graphs, fzf/npm
  spinners. They are a regular 2x4 dot pattern, so a tool could generate all
  of them with no drawing. This is the first candidate if the budget grows to 256.
- **Rarer characters**: the other Latin-1 signs (¤ ¦ ¨ ¯ ´ ¸ ¹ ³ ¾ Ð Þ ð þ Ý ý),
  the other CP1252 characters (‚ „ † ‡ ‰ ™ Œ œ Š š Ž ž Ÿ ƒ), dashed and half
  lines, diagonals ╲ ╳, more arrows (⇐ ⇒ ↳ ↖ …), more shapes and spinners
  (◇ ◉ ◐ …), ⌘ ⌃ ⌥ ⎇, sextants (mini.map `block('3x2')`).

## Notes for drawing

- Box drawing, block elements and Powerline separators must touch the cell
  edges so lines and bars join up, the same rule as CP437's 0xB0–0xDF.
- How to check: run Claude Code, neovim, tmux and btop on the emulator and look
  for `?`.
