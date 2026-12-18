#pragma once

class QQuickImageProvider;

namespace qs::win {

// Provedor "image://qswin-captura/": o retrato de uma janela ("janela/<endereço>") ou de um monitor
// ("tela/<nome>"). É o que o ScreencopyView do porte mostra; no Wayland isso é o protocolo de
// captura do compositor.
QQuickImageProvider* createCaptureProvider();

} // namespace qs::win
