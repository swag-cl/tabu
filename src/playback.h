// Interpretación: desenrolla repeticiones y saltos, y convierte la partitura en eventos MIDI.
#pragma once
#include "model.h"
#include <vector>
// Program: a es el instrumento y b dice cómo se toca: articulación (RseArt, bits 0-2) y afinación de la cuerda (bits 3-9). Sound: índice del sonido. Expr: 0..127. Vol y Pan: 0..10000. Wah: 0 nada, 1 abierto, 2 cerrado.
struct Ev { double tick; enum T : quint8 { Off, On, Bend, Program, Click, Sound, Expr, Vol, Pan, Wah } type; quint16 chan; qint16 a, b; quint16 track; };
struct Played { int bar; double start, len; };
struct TempoPoint { double tick, qpm; };
struct Performance {
    std::vector<Ev> events; std::vector<Played> order; std::vector<TempoPoint> tempos; double length = 0;
    struct Chan { int track; bool drum; int program; }; std::vector<Chan> chans;
    int at(double tick) const;                    // índice en order
    double qpm(double tick) const;
    double seconds(double from, double to) const;
};
QList<int> unroll(const Score &);
Performance perform(const Score &);
int neighbor(int midi, int key, int dir);  // nota vecina dentro de la armadura
