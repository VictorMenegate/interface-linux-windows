-- Lê do Hyprland do notebook as medidas das janelas (margens, borda, raio dos cantos) e escreve em
-- JSON. Como o gerar-atalhos.lua: executa os arquivos Lua de verdade com um `hl` de mentira que só
-- junta o que é passado a hl.config, na ordem (o custom/ sobrepõe o hyprland/).
--   lua gerar-aparencia.lua > aparencia.json
local HOME = os.getenv("HOME")
-- QS_HYPR: a pasta com os .lua do Hyprland (a cópia em entrada/hypr); sem ela, a do notebook.
local HYPR = os.getenv("QS_HYPR") or (HOME .. "/.config/hypr")
package.path = HYPR .. "/?.lua;" .. HYPR .. "/?/init.lua;" .. package.path

local cfg = {}
local function merge(dst, src)
    for k, v in pairs(src) do
        if type(v) == "table" and type(dst[k]) == "table" then merge(dst[k], v) else dst[k] = v end
    end
end
local function proxy()
    return setmetatable({}, { __index = function() return proxy() end, __call = function() return proxy() end })
end
hl = setmetatable({
    config = function(t) if type(t) == "table" then merge(cfg, t) end end,
}, { __index = function() return proxy() end })

for _, arquivo in ipairs({ "hyprland.general", "custom.general" }) do
    local ok, erro = pcall(require, arquivo)
    if not ok then io.stderr:write("aviso: " .. arquivo .. ": " .. tostring(erro) .. "\n") end
end

local g, d = cfg.general or {}, cfg.decoration or {}
local function n(v, padrao) return math.floor(tonumber(v) or padrao) end
-- vidro: "auto" (desfoque dos painéis só com placa de vídeo), "sempre" ou "nunca".
-- animacao_area_ms: duração do deslize ao trocar de área de trabalho (0 desliga). Não vem do
-- Hyprland: lá a curva e a velocidade são do compositor; aqui é um valor fixo que se pode editar.
print(string.format('{"gaps_in":%d,"gaps_out":%d,"border_size":%d,"rounding":%d,"animacao_area_ms":320,"vidro":"auto"}',
    n(g.gaps_in, 5), n(g.gaps_out, 10), n(g.border_size, 0), n(d.rounding, 0)))
