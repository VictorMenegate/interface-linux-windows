pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Win

// O que a shell pergunta ao Hyprland, respondido pelo Windows.
// Janelas e janela ativa vêm do WinDesktop. Áreas de trabalho vêm do komorebi quando ele está
// rodando (komorebic state); sem ele existe só a área 1.
Scope {
    id: root

    signal rawEvent(var event)
    property var atalhos: ({})          // nome -> GlobalShortcut vivo
    function atalhosMudaram() { reregistrar.restart() }

    // --- o que a shell lê
    property list<HyprlandWorkspace> listaAreas
    readonly property QtObject workspaces: QtObject { readonly property var values: root.listaAreas }
    property list<HyprlandMonitor> listaMonitores
    readonly property QtObject monitors: QtObject { readonly property var values: root.listaMonitores }
    readonly property HyprlandMonitor focusedMonitor: listaMonitores.length > 0 ? listaMonitores[0] : null
    readonly property HyprlandWorkspace focusedWorkspace: focusedMonitor?.activeWorkspace ?? null
    readonly property var activeToplevel: null

    // --- dados já no formato do `hyprctl -j`, para o serviço HyprlandData
    property int areaAtiva: 1
    property var areaDaJanela: ({})          // endereço -> número da área
    property int totalDeAreas: 1
    // "Solta" (floating) é a janela que o komorebi não arruma lado a lado: a que ele marca como
    // flutuante, a que ele não administra, ou todas quando ele não está rodando. A visão geral
    // deixa reposicionar as soltas; a arrumada volta para o lugar dela ao ser largada na mesma área.
    property var soltas: ({})                // endereço -> true
    readonly property var clientes: WinDesktop.clients.map(c => {
        const n = root.areaDaJanela[c.address] ?? root.areaAtiva
        const solta = !root.temKomorebi || root.soltas[c.address] === true || root.areaDaJanela[c.address] === undefined
        const lugar = solta ? undefined : root.lugares[c.address]
        return Object.assign({}, c, { workspace: { id: n, name: `${n}` }, floating: solta },
                             lugar ? { at: [lugar[0], lugar[1]], size: [lugar[2], lugar[3]] } : {})
    })

    // Onde cada janela FICARIA, para as áreas que não estão à vista. O komorebi só arruma as
    // janelas de uma área quando ela aparece; até lá cada uma guarda a posição que tinha na área de
    // onde veio, e na visão geral duas janelas mandadas para a mesma área apareciam uma em cima da
    // outra. Aqui se faz a mesma conta dele (BSP: a primeira fica com a metade esquerda, a segunda
    // com a metade de cima do que sobrou, e assim por diante), com as mesmas margens.
    property var ordemDasAreas: []           // por área: os contêineres do komorebi, cada um uma lista de endereços
    property var margens: ({ dentro: 4, fora: 5 })
    readonly property var lugares: {
        const m = root.focusedMonitor
        const u = m ? WinDesktop.workArea(m.name) : null
        if (!u || !(u.width > 0)) return {}
        const e = m.scale
        const fora = Math.max(0, root.margens.fora - root.margens.dentro) * e
        const dentro = root.margens.dentro * e
        const util = { x: (m.x + u.x) * e + fora, y: (m.y + u.y) * e + fora, w: u.width * e - 2 * fora, h: u.height * e - 2 * fora }
        const lugares = {}
        root.ordemDasAreas.forEach((conteineres, i) => {
            if (i + 1 === root.areaAtiva || conteineres.length === 0) return
            const partes = root.bsp(util, conteineres.length)
            conteineres.forEach((janelas, k) => {
                const r = partes[k]
                for (const a of janelas)
                    lugares[a] = [Math.round(r.x + dentro), Math.round(r.y + dentro), Math.round(r.w - 2 * dentro), Math.round(r.h - 2 * dentro)]
            })
        })
        return lugares
    }
    function bsp(area, n) {
        const partes = []
        let resto = area
        for (let i = 0; i < n; i++) {
            if (i === n - 1) { partes.push(resto); break }
            if (i % 2 === 0) {
                const w = resto.w / 2
                partes.push({ x: resto.x, y: resto.y, w: w, h: resto.h })
                resto = { x: resto.x + w, y: resto.y, w: resto.w - w, h: resto.h }
            } else {
                const h = resto.h / 2
                partes.push({ x: resto.x, y: resto.y, w: resto.w, h: h })
                resto = { x: resto.x, y: resto.y + h, w: resto.w, h: resto.h - h }
            }
        }
        return partes
    }
    readonly property var areasJson: {
        const lista = []
        for (let n = 1; n <= root.totalDeAreas; n++) {
            lista.push({ id: n, name: `${n}`, monitor: root.focusedMonitor?.name ?? "",
                         windows: root.clientes.filter(c => c.workspace.id === n).length,
                         hasfullscreen: false })
        }
        return lista
    }
    readonly property var monitoresJson: root.listaMonitores.map(m => ({
        id: m.id, name: m.name, description: m.description, x: m.x, y: m.y, width: m.width,
        height: m.height, scale: m.scale, focused: m.focused,
        activeWorkspace: { id: root.areaAtiva, name: `${root.areaAtiva}` },
        specialWorkspace: { id: 0, name: "" }, reserved: root.reservado(m)
    }))
    // O espaço que as barras ocupam em cada borda [esquerda, cima, direita, baixo], como o Hyprland
    // informa: a visão geral desconta isso ao pôr cada miniatura na célula da área.
    function reservado(m) {
        const u = WinDesktop.workArea(m.name)
        if (!(u.width > 0)) return [0, 0, 0, 0]
        const e = m.scale
        return [u.x * e, u.y * e, (m.width - u.x - u.width) * e, (m.height - u.y - u.height) * e].map(v => Math.max(0, Math.round(v)))
    }

    function monitorFor(screen) {
        if (!screen) return root.focusedMonitor
        for (const m of root.listaMonitores) if (m.name === screen.name) return m
        return root.focusedMonitor
    }

    // ---------------------------------------------------------------- atalhos de teclado
    // windows/atalhos.json é gerado no empacotamento a partir dos arquivos de atalhos do tema
    // (hyprland/keybinds.lua e custom/keybinds.lua). Cada atalho só é registrado no Windows se
    // tiver o que fazer aqui; os outros ficam com o Windows (Win+E, Win+V, Win+Shift+S...).
    property var listaDeAtalhos: []
    property var acoes: ({})             // id -> função(apertou)
    FileView {
        path: Quickshell.shellPath("windows/atalhos.json")
        onLoaded: { try { root.listaDeAtalhos = JSON.parse(text()) } catch (e) { console.warn(`[porte Windows] atalhos.json: ${e}`) } root.registrarAtalhos() }
        onLoadFailed: console.warn("[porte Windows] sem windows/atalhos.json: nenhum atalho de teclado")
    }
    Timer { id: reregistrar; interval: 150; onTriggered: root.registrarAtalhos() }

    // ---------------------------------------------------------------- aparência das janelas
    // windows/aparencia.json sai do Hyprland do notebook no empacotamento (gerar-aparencia.lua):
    // margens, borda e raio dos cantos. O raio é aplicado aqui (CantosDasJanelas.qml); as margens e a borda vão para a
    // configuração do komorebi, que o instalador escreve.
    FileView {
        path: Quickshell.shellPath("windows/aparencia.json")
        // "cantos": "windhawk" (gravado pelo instalador) = quem arredonda é o próprio Windows, pelo
        // mod do Windhawk; a camada de cantos da shell fica desligada.
        onLoaded: {
            try {
                const a = JSON.parse(text())
                WinDesktop.cornerRadius = a.cantos === "windhawk" ? 0 : (a.rounding ?? 0)
                // Duração, em ms, da animação de troca de área; 0 desliga.
                if (a.animacao_area_ms !== undefined) troca.duracao = a.animacao_area_ms
                root.margens = { dentro: a.gaps_in ?? 4, fora: a.gaps_out ?? 5 }
            } catch (e) { console.warn(`[porte Windows] aparencia.json: ${e}`) }
        }
    }
    CantosDasJanelas {}

    // O que um comando do tema vira no Windows. Devolve uma função, ou null se não há equivalente.
    function acaoDoComando(cmd) {
        if (/ipc call\s+TEST_ALIVE/.test(cmd)) return null       // "se a shell está viva, não faça nada"
        const m = cmd.match(/ipc call\s+(\w+)\s+(\w+)((?:\s+[\w.-]+)*)/)
        if (m) {
            const args = m[3].trim() === "" ? [] : m[3].trim().split(/\s+/)
            return apertou => { if (apertou) WinDesktop.ipcCall(m[1], m[2], args) }
        }
        if (cmd.includes("launch_first_available.sh")) {
            if (cmd.includes("'foot'")) return apertou => { if (apertou) Quickshell.execDetached(["wt.exe"]) }
            if (cmd.includes("'dolphin'")) return apertou => { if (apertou) Quickshell.execDetached(["explorer.exe"]) }
            return null
        }
        if (/^(loginctl|systemctl)\b/.test(cmd)) return apertou => { if (apertou) Quickshell.execDetached(["bash", "-c", cmd]) }
        return null
    }
    function acaoDoAtalho(a) {
        const arg = a.args?.[0]
        switch (a.tipo) {
        case "global": {
            const nome = `${arg}`.split(":")[1]
            if (!root.atalhos[nome]) return null
            return apertou => { const g = root.atalhos[nome]; if (g) { if (apertou) g.pressed(); else g.released() } }
        }
        case "exec_cmd": return root.acaoDoComando(`${arg}`)
        case "focus":
            if (!root.temKomorebi) return null
            if (arg?.workspace !== undefined && root.eArea(arg.workspace))
                return apertou => { if (apertou) root.komorebic(["focus-workspace", `${root.areaAlvo(arg.workspace) - 1}`]) }
            if (arg?.direction) return apertou => { if (apertou) root.komorebic(["focus", root.direcao(arg.direction)]) }
            return null
        case "window.move":
            if (!root.temKomorebi) return null
            if (arg?.workspace !== undefined && root.eArea(arg.workspace))
                // follow = false: a janela vai e a tela fica (Super+Alt+número no tema).
                return apertou => { if (apertou) root.komorebic([arg.follow === false ? "send-to-workspace" : "move-to-workspace", `${root.areaAlvo(arg.workspace) - 1}`]) }
            if (arg?.direction) return apertou => { if (apertou) root.komorebic(["move", root.direcao(arg.direction)]) }
            return null
        case "window.close":
            return apertou => { if (apertou && WinDesktop.activeWindow.address) WinDesktop.closeWindow(WinDesktop.activeWindow.address) }
        case "window.fullscreen":
            if (!root.temKomorebi) return null
            return apertou => { if (apertou) root.komorebic([arg?.mode === "maximized" ? "toggle-maximize" : "toggle-monocle"]) }
        case "window.float":
            if (!root.temKomorebi) return null
            return apertou => { if (apertou) root.komorebic(["toggle-float"]) }
        }
        return null
    }
    // A área de um atalho: um número ("4") ou um passo a partir da atual ("+1", "r-1", "m+1", como
    // no Hyprland; a letra diz entre quais áreas contar, e aqui são sempre as do monitor). O passo
    // é resolvido na hora do atalho e para na primeira e na última área.
    function eArea(v) { return /^([a-z]*[+-])?\d+$/.test(`${v}`) }
    function areaAlvo(v) {
        const m = `${v}`.match(/^[a-z]*([+-]\d+)$/)
        if (!m) return parseInt(v)
        return Math.min(Math.max(1, root.areaAtiva + parseInt(m[1])), Math.max(1, root.totalDeAreas))
    }
    function direcao(d) { return ({ l: "left", r: "right", u: "up", d: "down" })[d] ?? d }

    function registrarAtalhos() {
        if (!WinDesktop.primary) return      // a janela de Configurações não registra atalhos de novo
        const registro = []
        const acoes = {}
        const usados = {}
        root.listaDeAtalhos.forEach((a, id) => {
            const partes = `${a.teclas}`.split("+").map(p => p.trim())
            const tecla = partes.pop()
            // Do rato, só a roda (mouse_up e mouse_down) vira atalho aqui.
            if ((tecla.startsWith("mouse") && !/^mouse_(up|down)$/.test(tecla)) || tecla.startsWith("XF86") || a.opcoes?.mouse) return
            let mods = 0
            for (const p of partes) {
                const m = p.toUpperCase()
                if (m === "SUPER") mods |= WinHotkeys.Super
                else if (m === "SHIFT") mods |= WinHotkeys.Shift
                else if (m === "CTRL" || m === "CONTROL") mods |= WinHotkeys.Ctrl
                else if (m === "ALT") mods |= WinHotkeys.Alt
            }
            const sozinho = /^SUPER_[LR]$/i.test(tecla)
            if (sozinho && mods !== WinHotkeys.Super) return     // "segurar Super" não é atalho aqui
            const vk = sozinho ? 0 : WinHotkeys.keyCode(tecla)
            if (!sozinho && vk === 0) return
            const chave = `${mods}:${vk}`
            if (usados[chave]) return                            // vale o primeiro, como no Hyprland
            const acao = root.acaoDoAtalho(a)
            if (!acao) return
            usados[chave] = true
            acoes[id] = acao
            registro.push({ id: id, mods: mods, vk: vk, repeat: a.opcoes?.repeating === true })
        })
        root.acoes = acoes
        WinHotkeys.setBindings(registro)
        console.info(`[porte Windows] ${registro.length} atalhos de teclado ligados (de ${root.listaDeAtalhos.length} do tema)`)
    }
    Connections {
        target: WinHotkeys
        function onTriggered(id, apertou) { const acao = root.acoes[id]; if (acao) acao(apertou) }
    }
    onTemKomorebiChanged: reregistrar.restart()

    // A barra de tarefas do Windows sai de cena enquanto a shell roda.
    Component.onDestruction: if (WinDesktop.primary) WinDesktop.hideTaskbar = false

    // Os comandos que a shell manda ao Hyprland. Só os de área de trabalho têm equivalente por ora.
    function dispatch(comando) {
        let m = comando.match(/focus\(\{\s*workspace\s*=\s*"?([^"}\s]+)"?\s*\}\)/)
        if (m) {
            let alvo = m[1]
            let n = alvo === "r+1" || alvo === "e+1" || alvo === "+1" ? root.areaAtiva + 1
                  : alvo === "r-1" || alvo === "e-1" || alvo === "-1" ? root.areaAtiva - 1
                  : parseInt(alvo)
            if (!isNaN(n) && n >= 1) komorebic(["focus-workspace", `${n - 1}`])
            return
        }
        // Arrastar uma janela para outra área na visão geral:
        //   hl.dsp.window.move({ workspace = 2, follow = false, window = "address:0x1a2b" })
        m = comando.match(/window\.move\(\{.*?workspace\s*=\s*"?(\d+)"?.*?address:(0x[0-9a-fA-F]+)/)
        if (m) { root.moverJanela(m[2], parseInt(m[1]), /follow\s*=\s*true/.test(comando)); return }
        // Largar uma janela solta em outro ponto da mesma área:
        //   hl.dsp.window.move({ x = "512.3", y = "88", window = "address:0x1a2b" })
        m = comando.match(/window\.move\(\{\s*x\s*=\s*"?(-?[\d.]+)"?\s*,\s*y\s*=\s*"?(-?[\d.]+)"?.*?address:(0x[0-9a-fA-F]+)/)
        if (m) { WinDesktop.moveWindow(m[3], parseFloat(m[1]), parseFloat(m[2])); return }
        // Clicar numa janela da visão geral: hl.dsp.focus({window = "address:0x1a2b"})
        m = comando.match(/focus\(\{\s*window\s*=\s*"address:(0x[0-9a-fA-F]+)"/)
        if (m) { root.irParaJanela(m[1]); return }
        // Fechar pela visão geral: hl.dsp.window.close({window = "address:0x1a2b"})
        m = comando.match(/window\.close\(\{.*?address:(0x[0-9a-fA-F]+)/)
        if (m) { WinDesktop.closeWindow(m[1]); return }
        console.info(`[porte Windows] comando do Hyprland sem equivalente ainda: ${comando}`)
    }

    // O komorebi só age sobre "a janela em foco" da área à vista: não há comando que receba uma
    // janela. Mover a janela X para a área N vira então uma sequência:
    //   [ir à área de X, se não é a que está à vista] -> pôr X na frente -> mandar para N ->
    //   [voltar à área onde se estava] -> devolver a frente à shell.
    // Enquanto isso `segurarFoco` impede a visão geral de fechar (no Hyprland ela fica aberta) e
    // de a barra piscar com os estados do meio; a miniatura muda de lugar na hora, sem esperar.
    property bool segurarFoco: false
    property var passos: []
    property var passoAtual: null
    property var ultimoEstado: null
    property double inicioDaSequencia: 0
    // Cada passo é { cmd: [tipo, conteúdo] } (uma mensagem ao komorebi) ou { faz: função }, e
    // `ok(estado)` diz, pelo estado do komorebi, se o passo valeu. O seguinte parte assim que o
    // komorebi avisa o estado em que `ok` dá certo (ele avisa a cada mudança), sem espera fixa.
    // O komorebi DESCARTA o comando que chega com ele ocupado ("could not acquire window manager
    // lock", visto em 14/12), sem avisar quem mandou: se o aviso não vem em `prazo` ms, a shell
    // pergunta o estado e, não tendo valido, refaz o passo (com os de `refaz` antes) até 4 vezes.
    Timer { id: prazoDoPasso; onTriggered: root.passoSemAviso() }
    Timer { id: seguinte; interval: 30; onTriggered: root.rodarPasso() }

    function rodarPasso() {
        const p = root.passos.shift()
        root.passoAtual = p ?? null
        if (!p) {
            console.info(`[porte Windows] mudança de área da janela concluída em ${Date.now() - root.inicioDaSequencia} ms`)
            if (root.ultimoEstado) root.aplicarEstado(root.ultimoEstado)
            root.cliquesNaGuarda = WinDesktop.clickSerial()
            root.soltarFoco(12)
            return
        }
        // Já feito, pelo último estado (um "mandar" que valeu com atraso): não repete, senão iria
        // para a outra área a janela que estivesse em foco agora.
        if (p.jaFeito && root.ultimoEstado && p.jaFeito(root.ultimoEstado)) { root.rodarPasso(); return }
        p.perguntou = false
        if (p.cmd) WinKomorebi.send(p.cmd[0], p.cmd[1])
        else p.faz()
        if (!p.ok) { seguinte.restart(); return }
        if (root.ultimoEstado && p.ok(root.ultimoEstado)) { seguinte.restart(); return }
        prazoDoPasso.interval = p.prazo ?? 400
        prazoDoPasso.restart()
    }
    // Chegou estado novo do komorebi no meio de uma sequência.
    function passoConferir(s) {
        const p = root.passoAtual
        if (!p || !p.ok || !prazoDoPasso.running) return
        if (p.ok(s)) { prazoDoPasso.stop(); seguinte.restart() }
    }
    function passoSemAviso() {
        const p = root.passoAtual
        if (!p) return
        // Primeiro pergunta: o aviso pode só ter se perdido. A resposta chega por passoConferir.
        if (!p.perguntou) { p.perguntou = true; WinKomorebi.refresh(); prazoDoPasso.interval = 300; prazoDoPasso.restart(); return }
        // A resposta igual ao estado já conhecido não gera aviso: confere-se aqui com o que se tem.
        if (root.ultimoEstado && p.ok(root.ultimoEstado)) { seguinte.restart(); return }
        p.tentativas = (p.tentativas ?? 0) + 1
        if (p.senao) {
            // Passo com plano B (pôr a janela em foco): daqui em diante vale o outro jeito.
            root.passos = [p.senao].concat(root.passos)
        } else if (p.tentativas >= (p.limite ?? 4)) {
            console.info(`[porte Windows] o komorebi não obedeceu a "${(p.cmd ?? ["foco"]).join(" ")}" em ${p.tentativas} tentativas; desisti`)
            root.passos = p.seDesistir ?? []
        } else {
            root.passos = (p.refaz ? p.refaz() : []).concat([p], root.passos)
        }
        root.rodarPasso()
    }
    // Leituras do estado do komorebi (o mesmo JSON do `komorebic state`).
    function areaNoEstado(s, endereco) {
        const mon = s.monitors?.elements?.[s.monitors?.focused ?? 0]
        const areas = mon?.workspaces?.elements ?? []
        for (let i = 0; i < areas.length; i++) {
            for (const cont of areas[i].containers?.elements ?? [])
                for (const j of cont.windows?.elements ?? []) if (`0x${j.hwnd.toString(16)}` === endereco) return i + 1
            for (const j of areas[i].floating_windows?.elements ?? areas[i].floating_windows ?? [])
                if (j?.hwnd && `0x${j.hwnd.toString(16)}` === endereco) return i + 1
        }
        return 0
    }
    // A janela que o komorebi considera em foco na área à vista: é sobre ela que ele age.
    function focadaNoEstado(s) {
        const mon = s.monitors?.elements?.[s.monitors?.focused ?? 0]
        const area = mon?.workspaces?.elements?.[mon?.workspaces?.focused ?? 0]
        if (!area) return ""
        const alvo = area.maximized_window ?? null
        if (alvo?.hwnd) return `0x${alvo.hwnd.toString(16)}`
        const cont = area.monocle_container ?? area.containers?.elements?.[area.containers?.focused ?? 0]
        const j = cont?.windows?.elements?.[cont?.windows?.focused ?? 0]
        return j?.hwnd ? `0x${j.hwnd.toString(16)}` : ""
    }
    function areaAtivaNoEstado(s) {
        const mon = s.monitors?.elements?.[s.monitors?.focused ?? 0]
        return (mon?.workspaces?.focused ?? 0) + 1
    }

    // Fim da sequência: a frente volta para a shell e a trava fica mais 2,4 s de guarda. O komorebi,
    // depois de trocar de área, ainda põe uma janela na frente com atraso (visto em 14/12: 1 a 2 s
    // depois, com a máquina ocupada), e sem a guarda a visão geral se acharia "clicada fora" e
    // fecharia. Durante a guarda, frente perdida SEM clique do rato é retomada; com clique, foi o
    // usuário clicando fora, e a trava sai na hora para a visão geral fechar como sempre.
    property int cliquesNaGuarda: 0
    function soltarFoco(restam) {
        if (!root.segurarFoco) { root.aposSequencia(); return }
        const voltou = WinDesktop.shellHasFront()
        const clicou = WinDesktop.clickSerial() !== root.cliquesNaGuarda
        if (restam <= 0 || (clicou && !voltou)) { root.segurarFoco = false; root.aposSequencia(); return }
        if (!voltou) WinDesktop.focusShell()
        soltar.restam = restam - 1
        soltar.restart()
    }
    // Durante a sequência os estados de passagem não foram aplicados: vale o último.
    function aposSequencia() { if (root.ultimoEstado) root.aplicarEstado(root.ultimoEstado); WinKomorebi.refresh() }
    Timer { id: soltar; property int restam: 0; interval: 200; onTriggered: root.soltarFoco(restam) }

    function moverJanela(endereco, area, seguir) {
        if (!root.temKomorebi || isNaN(area) || area < 1 || root.segurarFoco) return
        const origem = root.areaDaJanela[endereco] ?? root.areaAtiva
        if (origem === area) return
        const aqui = root.areaAtiva
        root.segurarFoco = true

        // A miniatura muda de lugar já; se no fim o komorebi não tiver obedecido, a leitura
        // seguinte do estado dele a põe de volta.
        const mapa = Object.assign({}, root.areaDaJanela)
        mapa[endereco] = area
        root.areaDaJanela = mapa
        // E já ganha o lugar dela no lado a lado da área de destino.
        const ordem = root.ordemDasAreas.map(cs => cs.map(js => js.filter(a => a !== endereco)).filter(js => js.length > 0))
        while (ordem.length < area) ordem.push([])
        ordem[area - 1].push([endereco])
        root.ordemDasAreas = ordem

        const ir = n => ({ cmd: ["FocusWorkspaceNumber", n - 1], ok: s => root.areaAtivaNoEstado(s) === n })
        const fim = seguir ? area : aqui
        const voltar = fim !== origem ? [ir(fim)] : []
        // "Mandar a janela em foco" só pode partir com o komorebi tendo ESTA janela em foco: sem
        // conferir, foi parar na outra área a janela vizinha (visto em 14/12). Primeiro pondo-a na
        // frente pelo Windows; se o komorebi não perceber, andando o foco dele de janela em janela.
        const jaLa = s => root.areaNoEstado(s, endereco) === area
        const emFoco = s => root.focadaNoEstado(s) === endereco || jaLa(s)
        const focar = () => ({
            faz: () => WinDesktop.focusWindow(endereco), ok: emFoco, prazo: 350,
            senao: { cmd: ["CycleFocusWindow", "Next"], ok: emFoco, limite: 8, seDesistir: voltar }
        })
        const mandar = {
            cmd: ["SendContainerToWorkspaceNumber", area - 1],
            ok: jaLa, jaFeito: jaLa, refaz: () => [focar()], seDesistir: voltar
        }
        root.inicioDaSequencia = Date.now()
        root.passos = (origem !== aqui ? [ir(origem)] : []).concat([focar(), mandar], voltar)
        root.rodarPasso()
    }

    // Clicar numa janela da visão geral: se ela está em outra área, primeiro vai-se até lá.
    function irParaJanela(endereco) {
        const area = root.areaDaJanela[endereco] ?? root.areaAtiva
        if (!root.temKomorebi || area === root.areaAtiva || root.segurarFoco) { WinDesktop.focusWindow(endereco); return }
        irDepois.endereco = endereco
        WinKomorebi.send("FocusWorkspaceNumber", area - 1)
        irDepois.restart()
    }
    Timer { id: irDepois; property string endereco; interval: 200; onTriggered: WinDesktop.focusWindow(endereco) }
    function refreshWorkspaces() { WinKomorebi.refresh() }
    function refreshMonitors() {}
    function refreshToplevels() {}

    TrocaDeArea { id: troca }
    // Os comandos saem pelo soquete do komorebi (WinKomorebi), não mais pelo programa komorebic.
    // Aqui fica a tradução dos nomes de linha de comando, que o resto deste arquivo usa.
    function mensagemDe(args) {
        const maiuscula = t => t[0].toUpperCase() + t.slice(1)
        switch (args[0]) {
        case "focus-workspace": return ["FocusWorkspaceNumber", parseInt(args[1])]
        case "send-to-workspace": return ["SendContainerToWorkspaceNumber", parseInt(args[1])]
        case "move-to-workspace": return ["MoveContainerToWorkspaceNumber", parseInt(args[1])]
        case "focus": return ["FocusWindow", maiuscula(args[1])]
        case "move": return ["MoveWindow", maiuscula(args[1])]
        case "toggle-maximize": return ["ToggleMaximize"]
        case "toggle-monocle": return ["ToggleMonocle"]
        case "toggle-float": return ["ToggleFloat"]
        }
        return null
    }
    function komorebic(args) {
        if (!root.temKomorebi) return
        const m = root.mensagemDe(args)
        if (!m) { console.info(`[porte Windows] comando do komorebi sem tradução: ${args.join(" ")}`); return }
        if (args[0] === "focus-workspace") {
            const n = m[1] + 1
            if (n === root.areaAtiva) return
            troca.trocar(n > root.areaAtiva ? 1 : -1, () => WinKomorebi.send(m[0], m[1]))
            return
        }
        WinKomorebi.send(m[0], m[1])
    }

    // --- monitores: um por tela do Qt
    Component { id: fabricaMonitor; HyprlandMonitor {} }
    Component { id: fabricaArea; HyprlandWorkspace {} }
    function montarMonitores() {
        const lista = []
        Quickshell.screens.forEach((s, i) => {
            lista.push(fabricaMonitor.createObject(root, {
                id: i, name: s.name, description: s.model ?? s.name, x: s.x, y: s.y,
                width: s.width, height: s.height, scale: s.devicePixelRatio ?? 1, focused: i === 0
            }))
        })
        for (const m of root.listaMonitores) m.destroy()
        root.listaMonitores = lista
        root.montarAreas()
    }
    function montarAreas() {
        const lista = []
        for (let n = 1; n <= root.totalDeAreas; n++) {
            lista.push(fabricaArea.createObject(root, {
                id: n, name: `${n}`, active: n === root.areaAtiva, focused: n === root.areaAtiva,
                monitor: root.focusedMonitor
            }))
        }
        for (const a of root.listaAreas) a.destroy()
        root.listaAreas = lista
        const ativa = lista[root.areaAtiva - 1] ?? lista[0] ?? null
        for (const m of root.listaMonitores) m.activeWorkspace = ativa
    }
    Connections { target: Quickshell; function onScreensChanged() { root.montarMonitores() } }
    Component.onCompleted: { montarMonitores(); if (WinDesktop.primary) WinDesktop.hideTaskbar = true }

    // --- komorebi: o estado chega por aviso a cada mudança (WinKomorebi), sem consulta periódica.
    readonly property bool temKomorebi: WinKomorebi.available
    Connections {
        target: WinKomorebi
        function onStateChanged() {
            let s
            try { s = JSON.parse(WinKomorebi.state) } catch (e) { return }
            root.ultimoEstado = s
            if (root.segurarFoco && root.passoAtual) { root.passoConferir(s); return }   // estado de passagem
            root.aplicarEstado(s)
        }
    }
    function aplicarEstado(s) {
        const mon = s.monitors?.elements?.[s.monitors?.focused ?? 0]
        if (!mon) return
        const areas = mon.workspaces?.elements ?? []
        const mapa = {}
        const soltas = {}
        areas.forEach((a, i) => {
            for (const cont of a.containers?.elements ?? [])
                for (const j of cont.windows?.elements ?? []) mapa[`0x${j.hwnd.toString(16)}`] = i + 1
            for (const j of a.floating_windows?.elements ?? a.floating_windows ?? [])
                if (j?.hwnd) { mapa[`0x${j.hwnd.toString(16)}`] = i + 1; soltas[`0x${j.hwnd.toString(16)}`] = true }
        })
        if (JSON.stringify(soltas) !== JSON.stringify(root.soltas)) root.soltas = soltas
        const ordem = areas.map(a => (a.containers?.elements ?? [])
            .map(cont => (cont.windows?.elements ?? []).map(j => `0x${j.hwnd.toString(16)}`)).filter(js => js.length > 0))
        if (JSON.stringify(ordem) !== JSON.stringify(root.ordemDasAreas)) root.ordemDasAreas = ordem
        const ativa = (mon.workspaces?.focused ?? 0) + 1
        const mudou = ativa !== root.areaAtiva || areas.length !== root.totalDeAreas
        if (JSON.stringify(mapa) !== JSON.stringify(root.areaDaJanela)) {
            root.areaDaJanela = mapa
            WinDesktop.managedWindows = Object.keys(mapa)   // as de outras áreas ficam ocultas, mas contam
        }
        if (mudou) {
            root.totalDeAreas = Math.max(1, areas.length)
            root.areaAtiva = ativa
            root.montarAreas()
            root.rawEvent({ name: "workspace", data: `${ativa}` })
        }
    }

    // As janelas mudaram: o serviço HyprlandData refaz as contas dele.
    Connections {
        target: WinDesktop
        function onClientsChanged() { root.rawEvent({ name: "openwindow", data: "" }) }
        function onActiveWindowChanged() { root.rawEvent({ name: "activewindow", data: "" }) }
    }
}
