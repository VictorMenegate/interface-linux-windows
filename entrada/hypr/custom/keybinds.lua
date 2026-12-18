hl.bind("CTRL+SUPER+ALT+Slash", hl.dsp.exec_cmd("xdg-open ~/.config/hypr/custom/keybinds.lua"), {description = "Edit user keybinds"} )


-- Super + botão lateral de cima do mouse = print de uma área (Victor, 02/12/2026). No lugar do serviço
-- super-mouse-print do GNOME, que lia todo movimento do mouse (~3% de um núcleo) e aqui mandava um
-- Super+Print sem função. (Super + lateral de baixo, mouse:275, é o espaço escondido do end-4.)
hl.bind("SUPER + mouse:276", hl.dsp.global("quickshell:regionScreenshot"), { description = "Utilities: Screen snip (mouse)" })
