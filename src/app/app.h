// XSY Studio : l'interface (Dear ImGui), commune à Windows et à Linux.
#pragma once
#include <string>

namespace app {

void init(float dpiScale);
void frame();                       // dessine une image complète
void afterRender();                 // après ImGui::Render() : estompe ce qui est sous les fenêtres de dialogue
bool requestQuit();                 // true : on peut quitter ; false : une confirmation est affichée
bool quitConfirmed();               // l'utilisateur a confirmé la fermeture dans l'application
void openPath(const std::string& path);   // ouvrir un fichier (ligne de commande, glisser-déposer)
void shutdown();

} // namespace app
