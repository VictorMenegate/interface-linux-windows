-- Teclado igual ao do GNOME: ABNT2 primeiro, US como segundo; Super+Espaço alterna.
hl.config({
    input = {
        kb_layout = "br,us",
        kb_options = "grp:win_space_toggle",
        -- Mouse sem aceleração, como estava no GNOME (accel-profile 'flat', velocidade 0).
        accel_profile = "flat",
        sensitivity = 0,
    },
})

-- O touchpad continua com aceleração, como no GNOME (accel-profile 'default').
hl.device({ name = "elan0504:01-04f3:312a-touchpad", accel_profile = "adaptive" })

-- Desfoque desligado (27/11): cada passada pede cópias extras da tela inteira de cada monitor, e a
-- memória de vídeo da Vega (2 GB fixos) acabou duas vezes hoje, derrubando o Hyprland. No GNOME,
-- de 22/10 a 27/11, esse erro não apareceu nenhuma vez.
-- Religado só na sessão NVIDIA (01/12): lá quem desenha é a NVIDIA (4 GB) e a Vega só copia o
-- quadro pronto, então o motivo acima não vale; na sessão normal (desenho na Vega, hoje com 512 MB)
-- continua desligado. O end-4 já tira o desfoque de toda janela (rules.lua: no_blur em class .*);
-- o terminal é a exceção (custom/rules.lua), pedido do Victor: terminal transparente.
hl.config({
    decoration = {
        -- noise 0: o 0,05 do end-4 deixava o vidro granulado (Victor, 01/12)
        blur = { enabled = os.getenv("AQ_NO_KMS_REQUIREMENT") == "1", noise = 0 },
    },
})

-- Só na sessão "Hyprland (NVIDIA)" (AQ_NO_KMS_REQUIREMENT=1).
if os.getenv("AQ_NO_KMS_REQUIREMENT") == "1" then  -- sessão "Hyprland (NVIDIA)"
    -- Cursor desenhado dentro do quadro (01/12/2026). O de hardware (no_hardware_cursors = 0, que o
    -- README do fork pede para o modo MSC, que não usamos) é montado pela NVIDIA e posto na tela pela
    -- Vega, um buffer novo a cada movimento: ao mexer o mouse apareciam linhas rosas em volta dele,
    -- nem com use_cpu_buffer sumiram. No modo de cópia, o quadro já vai inteiro para a Vega.
    hl.config({ cursor = { no_hardware_cursors = 1 } })
    -- Nesta sessão o Hyprland roda sem o start-hyprland de propósito (se cair, não reabre em laço com a
    -- tela preta; o hyprland-auto abre o Hyprland normal). Esconde o aviso amarelo disso.
    hl.config({ misc = { disable_watchdog_warning = true } })
end

-- Sem borda nas janelas (Victor, 01/12/2026): a de 1 px do end-4 pega a cor do papel de parede e, com
-- o fundo azul, aparecia acinzentada em volta do Vitral. O foco continua visível pelo dim_inactive.
hl.config({ general = { border_size = 0 } })
