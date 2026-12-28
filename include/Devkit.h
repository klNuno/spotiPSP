#pragma once
#ifdef SPOTIPSP_DEVKIT
class Runtime;struct Browser;class Ui;class Art;
// Development builds only: commands read from command.json, the state written
// to state.json, and a demo library with invented songs, without network.
namespace Devkit {
void fetch();                                 // tries the addresses in fetch.flag
bool demo(Runtime&,Browser&,Ui&);            // true if ui-demo.flag asked for it
void step(Runtime&,Browser&,Ui&,Art&);
unsigned takeButtons();
}
#endif
