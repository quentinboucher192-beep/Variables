// Types Control Expert : élémentaires, ARRAY[a..b(,c..d)] OF T, STRING[n], DDT/DFB nommés.
#pragma once
#include <string>
#include <vector>
#include <utility>

namespace xsy {

struct TypeInfo {
    enum Kind { Elementary, Array, Named, Invalid } kind = Invalid;
    std::string name;                               // type élémentaire ou nommé (majuscules pour les élémentaires)
    std::vector<std::pair<long, long>> dims;        // bornes d'un tableau
    std::string elemType;                           // type des éléments d'un tableau (texte d'origine)
    int stringLen = 0;                              // STRING[n] (0 = taille par défaut)
    std::string error;                              // message si Invalid

    long count() const {                            // nombre d'éléments d'un tableau
        long n = 1;
        for (auto& d : dims) n *= (d.second - d.first + 1);
        return n;
    }
};

TypeInfo parseType(const std::string& text);
std::string formatArrayType(const std::vector<std::pair<long, long>>& dims, const std::string& elemType);
bool isElementaryName(const std::string& upperName);
bool isKnownEfb(const std::string& upperName);   // TON, TP, R_TRIG… (blocs de bibliothèque)

// Contrôle d'une valeur initiale pour un type élémentaire. Renvoie "" si correct, sinon le message.
std::string checkInitValue(const TypeInfo& t, const std::string& value);

// Libellé de l'élément d'indice linéaire k d'un tableau : "[3]" ou "[1,2]".
std::string arrayElementLabel(const TypeInfo& t, long k);

std::string toUpper(std::string s);
std::string trim(const std::string& s);
bool iequals(const std::string& a, const std::string& b);

} // namespace xsy
