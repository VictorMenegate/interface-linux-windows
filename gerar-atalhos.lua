-- Lê os atalhos do tema (os arquivos Lua do Hyprland) e escreve em JSON o que cada um faz.
-- Os arquivos são executados de verdade, com um `hl` de mentira que só anota as chamadas: assim
-- variáveis, laços e funções do Lua (terminal, browser, o laço das áreas de 1 a 10) saem resolvidos.
--   lua gerar-atalhos.lua > atalhos.json
local HOME = os.getenv("HOME")
-- QS_HYPR: a pasta com os .lua do Hyprland (a cópia em entrada/hypr); sem ela, a do notebook.
local HYPR = os.getenv("QS_HYPR") or (HOME .. "/.config/hypr")
package.path = HYPR .. "/?.lua;" .. HYPR .. "/?/init.lua;" .. package.path

local binds = {}
local function proxy(path)
    return setmetatable({}, {
        __index = function(_, k) return proxy(path == "" and k or (path .. "." .. k)) end,
        __call = function(_, ...) return { tipo = path, args = { ... } } end,
    })
end
hl = setmetatable({
    dsp = proxy(""),
    bind = function(keys, action, opts) binds[#binds + 1] = { keys = keys, action = action, opts = opts or {} } end,
}, { __index = function() return function() end end })

for _, arquivo in ipairs({ "hyprland.keybinds", "custom.keybinds" }) do
    local ok, erro = pcall(require, arquivo)
    if not ok then io.stderr:write("aviso: " .. arquivo .. ": " .. tostring(erro) .. "\n") end
end

local function json(v)
    local t = type(v)
    if t == "table" then
        if getmetatable(v) then return '"<objeto>"' end
        if #v > 0 or next(v) == nil then
            local p = {}
            for _, x in ipairs(v) do p[#p + 1] = json(x) end
            return "[" .. table.concat(p, ",") .. "]"
        end
        local p = {}
        for k, x in pairs(v) do p[#p + 1] = json(tostring(k)) .. ":" .. json(x) end
        table.sort(p)
        return "{" .. table.concat(p, ",") .. "}"
    elseif t == "string" then
        return '"' .. v:gsub('[%c"\\]', function(c)
            if c == '"' then return '\\"' elseif c == "\\" then return "\\\\" elseif c == "\n" then return "\\n" else return " " end
        end) .. '"'
    elseif t == "number" or t == "boolean" then return tostring(v)
    else return '"<' .. t .. '>"' end
end

-- Atalho cuja ação é uma função Lua (Super+1..0, por exemplo): a função é executada aqui, com um
-- `hl.dispatch` que só anota o que ela mandaria fazer, como se a área ativa fosse a 1. Se ela
-- despacha uma ação só, o atalho vira essa ação; se falha ou faz outra coisa, fica como "?".
local despachado
rawset(hl, "dispatch", function(a) despachado = (despachado == nil) and a or false end)
rawset(hl, "get_active_workspace", function() return { id = 1, name = "1" } end)
rawset(hl, "get_active_special_workspace", function() return nil end)
local function resolver(acao)
    if type(acao) ~= "function" then return acao end
    despachado = nil
    local ok = pcall(acao)
    if ok and type(despachado) == "table" then return despachado end
    return nil
end

local linhas = {}
for _, b in ipairs(binds) do
    local r = resolver(b.action)
    local a = type(r) == "table" and r or { tipo = "?", args = {} }
    linhas[#linhas + 1] = "  " .. json({ teclas = b.keys, tipo = a.tipo or "?", args = a.args or {}, opcoes = b.opts })
end
print("[\n" .. table.concat(linhas, ",\n") .. "\n]")
