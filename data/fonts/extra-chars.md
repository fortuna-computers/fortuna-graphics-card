# Terminal characters outside CP437

The built-in fonts are CP437 sheets (256 cells). Full-screen terminal programs
use many characters outside CP437, and today the terminal shows these as the
replacement `?`. This file lists the common ones, grouped and prioritized, so
they can be drawn on the fortuna font (task 7.7) and maybe on the others too.

Sources: default output and common configurations of **Claude Code**,
**neovim** (and popular plugins), **tmux**, and other curses/console programs
(htop, btop, mc, fzf, lazygit, git, systemd, man, Python rich/pip, shell
prompts). Every listed character is one cell wide. Every listed character is
missing from fortuna. Cells 0x91 0x92 0x9E 0x9F of fortuna and ibm hold
ã õ Ã Õ, so those two fonts also lack æ Æ ƒ ₧. toshiba and vga have them.

Priority:
- **1**: drawn by the default setup of the target programs, or by every Portuguese text.
  Without it, the screen shows `?`.
- **2**: common in popular configurations, plugins and other console programs.
- **3**: nice to have.

Out of scope:
- **Emoji** (✅ 🚀 ⚡ …): two cells wide and in color. The terminal keeps the width,
  so the layout survives, but the cells show the replacement character.
- **Nerd Font icons** (Private Use Area U+E000–U+F8FF outside Powerline, and the
  planes beyond): thousands of glyphs. Setups such as LazyVim and many tmux themes
  have a plain text option. The Powerline separators are the only exception (group 9).
- **Combining marks**: the terminal drops them (one character per cell, see
  `doc/modules/terminal.md`).

## Summary

| # | Group | Count | Priority | How to make |
| --- | --- | --- | --- | --- |
| 1 | Latin-1 completion | 39 | 1 | draw |
| 2 | Typography (CP1252, man pages) | 30 | 1–2 | draw |
| 3 | Box drawing completion | 36 | 1–2 | draw (or generate) |
| 4 | Block elements completion | 24 | 1 | generate |
| 5 | Geometric shapes | 24 | 1–3 | draw |
| 6 | Arrows | 18 | 2 | draw |
| 7 | Check marks, stars, dingbats | 20 | 1–2 | draw |
| 8 | Technical symbols | 15 | 1–3 | draw |
| 9 | Powerline separators (PUA) | 9 | 2 | draw |
| | **Subtotal: hand-drawn set** | **215** | | fits one more 32x8 sheet |
| 10 | Braille patterns (minimaps, graphs, spinners) | 256 | 1 | generate |
| 11 | Sextants (mini.map 3x2) | 60 | 3 | generate |

Groups 4, 10 and 11 are regular dot or block patterns. A small generator can
compute them for any cell size, which is easier than drawing them by hand, and
they would then work in every font. Box drawing could also be generated, but
fonts often draw lines in their own style.

## 1. Latin-1 completion (priority 1)

CP437 has only part of Latin-1 (U+00A0–U+00FF). Most of the missing ones are
Portuguese, Spanish, French or Nordic letters (À Á Â Ê Í Ó Ô Ú …), so ordinary
text, file names and Claude's answers hit them all the time.

| Char | Code point | Char | Code point | Char | Code point |
| --- | --- | --- | --- | --- | --- |
| ¤ | U+00A4 | À | U+00C0 | Ú | U+00DA |
| ¦ | U+00A6 | Á | U+00C1 | Û | U+00DB |
| ¨ | U+00A8 | Â | U+00C2 | Ý | U+00DD |
| © | U+00A9 | Æ | U+00C6 | Þ | U+00DE |
| soft hyphen (draw as `-`) | U+00AD | È | U+00C8 | æ | U+00E6 |
| ® | U+00AE | Ê | U+00CA | ð | U+00F0 |
| ¯ | U+00AF | Ë | U+00CB | ø | U+00F8 |
| ³ | U+00B3 | Ì | U+00CC | ý | U+00FD |
| ´ | U+00B4 | Í | U+00CD | þ | U+00FE |
| ¸ | U+00B8 | Î | U+00CE | | |
| ¹ | U+00B9 | Ï | U+00CF | | |
| ¾ | U+00BE | Ð | U+00D0 | | |
| | | Ò | U+00D2 | | |
| | | Ó | U+00D3 | | |
| | | Ô | U+00D4 | | |
| | | × | U+00D7 | | |
| | | Ø | U+00D8 | | |
| | | Ù | U+00D9 | | |

## 2. Typography (priority 1–2)

Smart quotes, dashes and the ellipsis show up in Claude's answers, in man pages
(groff UTF-8 output uses ‐ − ‘ ’ “ ” —) and in web text. The rest of CP1252
also shows up in pasted text.

| Char | Code point | Name | Used by | Pri |
| --- | --- | --- | --- | --- |
| ‘ | U+2018 | left single quote | Claude, man, prose | 1 |
| ’ | U+2019 | right single quote / apostrophe | Claude, man, prose | 1 |
| “ | U+201C | left double quote | Claude, man, prose | 1 |
| ” | U+201D | right double quote | Claude, man, prose | 1 |
| – | U+2013 | en dash | Claude, prose | 1 |
| — | U+2014 | em dash | Claude, man | 1 |
| … | U+2026 | ellipsis | Claude Code (spinner text, truncation), many TUIs | 1 |
| ‐ | U+2010 | hyphen | man pages (groff) | 1 |
| − | U+2212 | minus sign | man pages (groff) | 1 |
| € | U+20AC | euro sign | prose | 1 |
| ‑ | U+2011 | non-breaking hyphen | prose | 2 |
| ‚ | U+201A | low single quote | CP1252 | 3 |
| „ | U+201E | low double quote | CP1252 | 3 |
| † | U+2020 | dagger | man, prose | 3 |
| ‡ | U+2021 | double dagger | CP1252 | 3 |
| ‰ | U+2030 | per mille | CP1252 | 3 |
| ′ | U+2032 | prime | prose | 3 |
| ″ | U+2033 | double prime | prose | 3 |
| ‹ | U+2039 | single left angle quote | neovim `listchars` precedes | 2 |
| › | U+203A | single right angle quote | neovim `listchars` extends, prompts | 2 |
| ‾ | U+203E | overline | gitsigns `topdelete` sign | 2 |
| ™ | U+2122 | trade mark | prose | 3 |
| ƒ | U+0192 | f with hook | CP1252 (fortuna, ibm only) | 3 |
| Œ | U+0152 | ligature OE | CP1252 | 3 |
| œ | U+0153 | ligature oe | CP1252 | 3 |
| Š | U+0160 | S with caron | CP1252 | 3 |
| š | U+0161 | s with caron | CP1252 | 3 |
| Ž | U+017D | Z with caron | CP1252 | 3 |
| ž | U+017E | z with caron | CP1252 | 3 |
| Ÿ | U+0178 | Y with diaeresis | CP1252 | 3 |

## 3. Box drawing completion (priority 1–2)

CP437 has light and double lines and their mixes. Missing are the rounded
corners (Claude Code's boxes, neovim floats with `border=rounded`, tmux popups,
fzf, lazygit, btop, rich panels), heavy lines (tmux `pane-border-lines heavy`,
rich tables, gitsigns, fzf marker), dashed lines, half lines (rich/pip
progress bars) and diagonals (diffview filler).

| Char | Code point | Name | Used by | Pri |
| --- | --- | --- | --- | --- |
| ╭ | U+256D | arc down and right | Claude Code, nvim floats, tmux popups, fzf, lazygit, btop | 1 |
| ╮ | U+256E | arc down and left | same | 1 |
| ╯ | U+256F | arc up and left | same | 1 |
| ╰ | U+2570 | arc up and right | same | 1 |
| ━ | U+2501 | heavy horizontal | tmux heavy borders, pip/rich progress bars, rich tables | 1 |
| ┃ | U+2503 | heavy vertical | tmux heavy, gitsigns signs, fzf marker, mini.map scrollbar | 1 |
| ┏ | U+250F | heavy down and right | tmux heavy borders, rich tables | 2 |
| ┓ | U+2513 | heavy down and left | same | 2 |
| ┗ | U+2517 | heavy up and right | same | 2 |
| ┛ | U+251B | heavy up and left | same | 2 |
| ┣ | U+2523 | heavy vertical and right | same | 2 |
| ┫ | U+252B | heavy vertical and left | same | 2 |
| ┳ | U+2533 | heavy down and horizontal | same | 2 |
| ┻ | U+253B | heavy up and horizontal | same | 2 |
| ╋ | U+254B | heavy cross | same | 2 |
| ┡ | U+2521 | down light, up and right heavy | rich tables (header rule) | 2 |
| ┩ | U+2529 | down light, up and left heavy | rich tables | 2 |
| ╇ | U+2547 | down light, up and horizontal heavy | rich tables | 2 |
| ┄ | U+2504 | light triple dash horizontal | nvim plugins, separators | 2 |
| ┆ | U+2506 | light triple dash vertical | gitsigns `untracked` sign | 2 |
| ┈ | U+2508 | light quadruple dash horizontal | separators | 3 |
| ┊ | U+250A | light quadruple dash vertical | indent guides | 2 |
| ╌ | U+254C | light double dash horizontal | separators | 3 |
| ╎ | U+254E | light double dash vertical | indent guides | 3 |
| ╴ | U+2574 | light left | half lines, tree views | 3 |
| ╵ | U+2575 | light up | half lines | 3 |
| ╶ | U+2576 | light right | half lines, tree views | 3 |
| ╷ | U+2577 | light down | half lines | 3 |
| ╸ | U+2578 | heavy left | pip/rich progress bar head | 1 |
| ╹ | U+2579 | heavy up | half lines | 3 |
| ╺ | U+257A | heavy right | pip/rich progress bar tail | 1 |
| ╻ | U+257B | heavy down | half lines | 3 |
| ╱ | U+2571 | diagonal up-right | diffview `fillchars diff:╱` | 2 |
| ╲ | U+2572 | diagonal down-right | diagrams | 3 |
| ╳ | U+2573 | diagonal cross | diagrams | 3 |
| ┅ | U+2505 | heavy triple dash horizontal | separators | 3 |

## 4. Block elements completion (priority 1)

CP437 has ▀ ▄ █ ▌ ▐ ░ ▒ ▓. The missing ones draw bar graphs and sparklines
(btop, htop bar mode, sparkline tools), thin signs and indent guides
(gitsigns ▎, indent-blankline ▏, Claude Code's input cursor ▏), Claude Code's
logo (▐▛███▜▌ / ▝▜█████▛▘ / ▘▘ ▝▝) and mini.map block encodings (quadrants).
All are fractions of the cell, so they can be generated.

| Chars | Code points | Name | Used by |
| --- | --- | --- | --- |
| ▁ ▂ ▃ | U+2581–U+2583 | lower 1/8, 2/8, 3/8 | btop, sparklines |
| ▅ ▆ ▇ | U+2585–U+2587 | lower 5/8, 6/8, 7/8 | btop, sparklines |
| ▉ ▊ ▋ | U+2589–U+258B | left 7/8, 6/8, 5/8 | progress bars |
| ▍ ▎ ▏ | U+258D–U+258F | left 3/8, 2/8, 1/8 | gitsigns, indent-blankline, progress bars |
| ▔ | U+2594 | upper 1/8 | underlines, tab bars |
| ▕ | U+2595 | right 1/8 | borders |
| ▖ ▗ ▘ ▙ ▚ ▛ ▜ ▝ ▞ ▟ | U+2596–U+259F | quadrants | Claude Code logo, mini.map `block('2x2')` |

## 5. Geometric shapes (priority 1–3)

CP437 has ■ ▬ ▲ ► ▼ ◄ ○ ◘ ◙. ● is the most important missing one: Claude Code
tool status, `systemctl status`, git graphs, lazy.nvim.

| Char | Code point | Name | Used by | Pri |
| --- | --- | --- | --- | --- |
| ● | U+25CF | black circle | Claude Code, systemctl, lazy.nvim, lazygit, git graph tools | 1 |
| ◆ | U+25C6 | black diamond | lists, git graph tools | 2 |
| ◇ | U+25C7 | white diamond | lists | 3 |
| □ | U+25A1 | white square | checkboxes, lists | 2 |
| ▪ | U+25AA | small black square | bullets, rich | 2 |
| ▫ | U+25AB | small white square | bullets | 3 |
| ▶ | U+25B6 | black right triangle | lazygit, nvim-tree, folds | 2 |
| ◀ | U+25C0 | black left triangle | statuslines | 3 |
| ▸ | U+25B8 | small right triangle | nvim folds and trees (closed) | 2 |
| ▾ | U+25BE | small down triangle | nvim folds and trees (open) | 2 |
| ▹ | U+25B9 | small white right triangle | trees | 3 |
| ▿ | U+25BF | small white down triangle | trees | 3 |
| △ | U+25B3 | white up triangle | sort marks, warnings | 3 |
| ▽ | U+25BD | white down triangle | sort marks | 3 |
| ◉ | U+25C9 | fisheye | selections, radio buttons | 3 |
| ◍ | U+25CD | circle with vertical fill | mason.nvim package marks | 2 |
| ◎ | U+25CE | bullseye | radio buttons | 3 |
| ◯ | U+25EF | large circle | lazygit, git graph tools | 2 |
| ◐ | U+25D0 | circle left half black | spinners | 3 |
| ◑ | U+25D1 | circle right half black | spinners | 3 |
| ◒ | U+25D2 | circle lower half black | spinners | 3 |
| ◓ | U+25D3 | circle upper half black | spinners | 3 |
| ◦ | U+25E6 | white bullet | nested lists | 2 |
| ◢ | U+25E2 | black lower right triangle | statusline separators | 3 |

## 6. Arrows (priority 2)

CP437 has ← ↑ → ↓ ↔ ↕ ↨ (tmux `pane-border-indicators arrows` and Claude
Code's token counter use these). The missing ones come from prompts, keymap
hints and `listchars`/`showbreak`.

| Char | Code point | Name | Used by |
| --- | --- | --- | --- |
| ↖ ↗ ↘ ↙ | U+2196–U+2199 | diagonal arrows | diagrams, keymap hints |
| ↩ | U+21A9 | left arrow with hook | keymap hints |
| ↪ | U+21AA | right arrow with hook | neovim `showbreak` |
| ↲ | U+21B2 | down arrow tip left | neovim `listchars eol` |
| ↳ | U+21B3 | down arrow tip right | trees, wrapped lines |
| ↵ | U+21B5 | carriage return arrow | `listchars eol`, keymap hints |
| ⇐ | U+21D0 | double left arrow | prose, docs |
| ⇒ | U+21D2 | double right arrow | prose, docs |
| ⇑ | U+21D1 | double up arrow | prose |
| ⇓ | U+21D3 | double down arrow | prose |
| ⇕ | U+21D5 | double up-down arrow | starship (branch diverged) |
| ⇡ | U+21E1 | up dashed arrow | starship (ahead) |
| ⇣ | U+21E3 | down dashed arrow | starship (behind) |
| ➜ | U+279C | heavy round-tipped arrow | oh-my-zsh prompt, which-key, mason, lazy.nvim |
| ➔ | U+2794 | heavy wide-headed arrow | prompts |

## 7. Check marks, stars, dingbats (priority 1–2)

| Char | Code point | Name | Used by | Pri |
| --- | --- | --- | --- | --- |
| ✓ | U+2713 | check mark | Claude Code, mason, test runners, prompts | 1 |
| ✔ | U+2714 | heavy check mark | test runners, rich | 1 |
| ✗ | U+2717 | ballot X | Claude Code, oh-my-zsh prompt, mason | 1 |
| ✘ | U+2718 | heavy ballot X | test runners, prompts | 1 |
| ✕ | U+2715 | multiplication X | close buttons | 2 |
| ✢ | U+2722 | four teardrop asterisk | Claude Code spinner | 1 |
| ✳ | U+2733 | eight spoked asterisk | Claude Code spinner | 1 |
| ✶ | U+2736 | six pointed star | Claude Code spinner | 1 |
| ✻ | U+273B | teardrop asterisk | Claude Code spinner and welcome | 1 |
| ✽ | U+273D | heavy teardrop asterisk | Claude Code spinner | 1 |
| ❯ | U+276F | heavy right angle quote | Claude Code menus, starship/pure prompts | 1 |
| ❮ | U+276E | heavy left angle quote | prompts (vi mode) | 2 |
| ★ | U+2605 | black star | ratings, favorites | 2 |
| ☆ | U+2606 | white star | ratings | 2 |
| ☐ | U+2610 | ballot box | Claude Code todo list | 1 |
| ☑ | U+2611 | ballot box with check | todo lists | 2 |
| ☒ | U+2612 | ballot box with X | Claude Code todo list (done) | 1 |
| ⚠ | U+26A0 | warning sign | Claude Code, diagnostics | 1 |
| ⚙ | U+2699 | gear | settings menus | 3 |
| ❘ | U+2758 | light vertical bar | statusline separators | 3 |

## 8. Technical symbols (priority 1–3)

| Char | Code point | Name | Used by | Pri |
| --- | --- | --- | --- | --- |
| ⏺ | U+23FA | black circle for record | Claude Code (tool call and message bullet) | 1 |
| ⎿ | U+23BF | bottom left corner | Claude Code (tool result connector) | 1 |
| ⏵ | U+23F5 | play | Claude Code (`⏵⏵ accept edits on`) | 1 |
| ⏸ | U+23F8 | pause | Claude Code (`⏸ plan mode on`) | 1 |
| ∴ | U+2234 | therefore | Claude Code (thinking) | 1 |
| ⏎ | U+23CE | return symbol | keymap hints | 2 |
| ␣ | U+2423 | open box (visible space) | neovim `listchars nbsp` | 2 |
| ≠ | U+2260 | not equal | prose, code ligature fallbacks | 2 |
| ⋯ | U+22EF | midline ellipsis | truncation | 3 |
| ⋮ | U+22EE | vertical ellipsis | menus | 3 |
| λ | U+03BB | lambda | prompts, Haskell | 2 |
| ⎇ | U+2387 | alternative key (branch) | statuslines without Nerd Fonts | 2 |
| ⌘ | U+2318 | command key | keymap hints | 3 |
| ⌃ | U+2303 | control key | keymap hints | 3 |
| ⌥ | U+2325 | option key | keymap hints | 3 |

## 9. Powerline separators (priority 2)

Private Use Area code points that Powerline-patched and Nerd Fonts share. They
show up in tmux status bars (tmux-powerline, catppuccin, many themes) and neovim
statuslines (lualine, airline). Each separator is a full-height shape. The
triangles and half circles cover the whole cell height, so the bars join up.

| Char | Code point | Name |
| --- | --- | --- |
|  | U+E0A0 | branch |
|  | U+E0A1 | line number |
|  | U+E0A2 | padlock |
|  | U+E0B0 | right-pointing solid triangle |
|  | U+E0B1 | right-pointing thin angle |
|  | U+E0B2 | left-pointing solid triangle |
|  | U+E0B3 | left-pointing thin angle |
|  | U+E0B4 | right half circle (rounded tab end) |
|  | U+E0B6 | left half circle (rounded tab start) |

## 10. Braille patterns (priority 1, generated)

U+2800–U+28FF, all 256. Each cell is 2 columns × 4 rows of dots, and bit *n* of
`code − 0x2800` is dot *n+1* in Braille order:

```
dot 1 (0x01)  dot 4 (0x08)
dot 2 (0x02)  dot 5 (0x10)
dot 3 (0x04)  dot 6 (0x20)
dot 7 (0x40)  dot 8 (0x80)
```

Used by:
- **neovim minimap plugins**: minimap.vim (through code-minimap), neominimap.nvim
  and mini.map (default `dot('4x2')` encoding) draw the minimap with these.
- **Graphs**: btop, htop graph meters, gping, bottom.
- **Spinners**: fzf, npm, ora-style CLIs (⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏).

U+2800 (blank) must be drawn as an empty cell, not as the replacement.

## 11. Sextants (priority 3, generated)

U+1FB00–U+1FB3B (60 characters, from Symbols for Legacy Computing): each cell
is split into 2 columns × 3 rows, and these are the 2⁶ = 64 patterns except
the four that already exist elsewhere (blank, █, ▌, ▐). mini.map draws these
with `block('3x2')`. A complete mini.map set also needs groups 4 and 10 (the
`block('2x2')` quadrants and the default `dot` encodings). mini.map's scrollbar
uses █ (in CP437) and ┃ (group 3).

## Notes for drawing (task 7.7)

- 215 hand-drawn characters fit one extra 32x8 sheet, with 41 cells left for
  later. Groups 4, 10 and 11 (340 characters) are best generated in
  `fvf-convert` or a small tool, for any font size.
- Box drawing and block characters must touch the cell edges so lines join
  (same rule as CP437's 0xB0–0xDF).
- How to check: run Claude Code, neovim with a minimap plugin, tmux and btop on
  the emulator and look for `?`. A debug log of the code points the terminal
  replaced would find the missing ones by looking instead of guessing.
