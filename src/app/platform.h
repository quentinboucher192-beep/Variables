// Ce que l'application demande au système (Windows en production, Linux pour le développement).
#pragma once
#include <string>
#include <vector>

namespace plat {

enum FileKind { FK_ANY, FK_XSY, FK_XEF, FK_ZEF, FK_TYPES, FK_XDD, FK_XDB };
bool hasNativeDialogs();
std::string openFileDialog(FileKind kind = FK_ANY);                                // "" si annulé
std::string saveFileDialog(const std::string& suggestedPath, FileKind kind = FK_XSY);  // "" si annulé
bool readFile(const std::string& path, std::string& out, std::string& err);
bool writeFileAtomic(const std::string& path, const std::string& data, std::string& err);
std::string configDir();                                       // dossier des réglages (créé au besoin)
std::vector<std::string> takeDroppedFiles();
void setWindowTitle(const std::string& title);
std::string fileName(const std::string& path);

} // namespace plat
