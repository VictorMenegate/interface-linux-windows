#pragma once

#include <qlist.h>
#include <qvariant.h>

namespace qs::win::corners {

// Cantos arredondados nas janelas dos programas, no raio do Hyprland.
//
// Não é recorte da janela (SetWindowRgn): medido em 07/12/2026, o Windows pinta o fundo dos
// programas que desenham a própria barra de título (Bloco de Notas, Terminal, Explorador) por fora
// do recorte, e o Edge/Chrome desfaz o recorte sozinho. O arredondado do próprio Windows 11 só
// existe com aceleração de vídeo e tem raio fixo de 8 px.
//
// O que se faz: a shell desenha, por cima de cada canto de janela, um pedacinho do papel de parede
// na forma do "lado de fora" do arco. Isto aqui só calcula ONDE: para cada monitor, os cantos que
// estão à vista e têm a área de trabalho atrás (canto coberto por outra janela, ou de janela sobre
// outra janela, fica de fora, senão apareceria um remendo de papel de parede no meio de uma janela).
//
// Devolve { <nome da tela>: { fundo: <endereço da janela de fundo da shell>, cantos: [{x, y, r, c}] } }
// com x/y/r em pixels lógicos relativos à tela e c = 0 cima-esquerda, 1 cima-direita, 2 baixo-esquerda,
// 3 baixo-direita. `appWindows` são as janelas de programa (HWND em void*).
QVariantMap compute(const QList<void*>& appWindows, int radius);

// Avisa (na thread da interface) quando alguma janela muda de lugar ou de tamanho.
void watchMoves(void (*changed)());

// Dá à camada dos cantos (uma janela da shell do tamanho da tela) a forma exata dos remendos: ela
// só existe nesses pedacinhos, e o clique em qualquer outro lugar vai para o que está embaixo.
// (A marca "deixa o clique passar" do Qt não pegou nessa janela: em 07/12/2026 ela tampou o rato na
// tela inteira.) `corners` é a lista de uma tela, como devolvida por compute(); `ratio`, a escala.
void shape(void* window, const QVariantList& corners, qreal ratio);

} // namespace qs::win::corners
