#include "../firmware/terminal.h"
#include <assert.h>
#include <stdio.h>

// Test adapter. No dictionary or panel required.
unsigned vocab_count(void){ return 3; }
bool draw_word(uint8_t *frame, unsigned id, bool dark){
    (void)frame; (void)id; (void)dark;
    return false;
}
static terminal_t ui = {.dashboard=true};
static catalog_t cards = {.words=3};
static int64_t ms;
static void press(unsigned key, int duration){
    terminal_scan(&ui,&cards,ms+=50,key);
    terminal_scan(&ui,&cards,ms+=50,key);
    terminal_scan(&ui,&cards,ms+=duration-50,0);
    assert(terminal_scan(&ui,&cards,ms+=50,0));
}
int main(void){
    terminal_scan(&ui,&cards,50,0);
    ms=50;
    press(KEY_DOWN,100);
    assert(ui.menu && ui.selection==0);
    press(KEY_DOWN,100);
    press(KEY_FRONT,100);
    assert(ui.view==EQUITY && !ui.menu);
    press(KEY_FRONT,800);
    assert(ui.period==HALF_YEAR);
    press(KEY_UP,100);
    assert(ui.view==FX);
    press(KEY_FRONT,100);
    assert(ui.view==HOME && !ui.manual);
    press(KEY_DOWN,100);
    press(KEY_UP,100);
    press(KEY_UP,100);
    press(KEY_FRONT,100);
    assert(ui.view==WORD);
    unsigned first=ui.word;
    press(KEY_DOWN,100);
    assert(first!=ui.word);
    press(KEY_UP,100);
    assert(first==ui.word);
    assert(terminal_scan(&ui,&cards,ms+60000,0));
    assert(ui.view==HOME);
    puts("PASS menu, graph periods, study history and timeout");
}
