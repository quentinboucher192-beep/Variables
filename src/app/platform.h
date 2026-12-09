// Ce que l'application demande au système (Windows en production, Linux pour le développement).
#pragma once
#include <string>
#include <vector>

namespace plat {

bool hasNativeDialogs();
std::string openFileDialog();                                  // "" si annulé
std::string saveFileDialog(const std::string& suggestedPath);  // "" si annulé
bool readFile(const std::string& path, std::string& out, std::string& err);
bool writeFileAtomic(const std::string& path, const std::string& data, std::string& err);
std::string configDir();                                       // dossier des réglages (créé au besoin)
std::vector<std::string> takeDroppedFiles();
void setWindowTitle(const std::string& title);
std::string fileName(const std::string& path);

} // namespace plat
