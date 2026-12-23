#pragma once

namespace EvoSelectors {
enum class Mode { Other, Pan, Path, EQ, Filters, Aux, AuxB, Comp, Lim, Gate, Plugin };

// Physical QCon REC row (MCU channel 1, notes 0x00..0x07).
constexpr bool isRecordNote(int status,int note) {
    return (status==0x90||status==0x80)&&note>=0&&note<8;
}
constexpr Mode modeForButton(int button,bool blue) {
    switch(button) {
        case 1: return blue?Mode::Path:Mode::Pan;
        case 2: return blue?Mode::Filters:Mode::EQ;
        case 3: return blue?Mode::AuxB:Mode::Aux;
        case 4: return blue?Mode::Plugin:Mode::Comp;
        case 5: return Mode::Lim;
        case 6: return Mode::Gate;
        default: return Mode::Other;
    }
}
constexpr int buttonForMode(Mode mode) {
    switch(mode) {
        case Mode::Pan: case Mode::Path: return 1;
        case Mode::EQ: case Mode::Filters: return 2;
        case Mode::Aux: case Mode::AuxB: return 3;
        case Mode::Comp: case Mode::Plugin: return 4;
        case Mode::Lim: return 5;
        case Mode::Gate: return 6;
        default: return -1;
    }
}
constexpr int wrapPage(int page,int count,bool backwards) {
    return count>0?((page%count+count+(backwards?-1:1))%count):0;
}
// State is tracked per physical unit, not track or bank.
struct Buttons {
    bool held[2][8]{};
    bool blue() const { return held[0][0]||held[1][0]; }
    bool update(int unit,int button,bool down) {
        if(unit<0||unit>=2||button<0||button>=8)return false;
        const bool rising=down&&!held[unit][button];
        held[unit][button]=down;
        return rising;
    }
};
}
