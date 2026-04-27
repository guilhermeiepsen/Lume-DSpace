#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <iomanip>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include "json.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

using json = nlohmann::json;

// --- FUNÇÕES DE LEITURA E LIMPEZA ---

std::string ler_arquivo(const std::string& caminho) {
    std::ifstream arquivo(caminho);
    if (!arquivo.is_open()) {
        throw std::runtime_error("Nao foi possivel abrir o arquivo: " + caminho);
    }
    std::stringstream buffer;
    buffer << arquivo.rdbuf();
    return buffer.str();
}

void cleanJSON5(std::string& str) {
    bool in_string = false, in_single_comment = false, in_multi_comment = false;
    std::string temp;
    temp.reserve(str.length());

    for (size_t i = 0; i < str.length(); ++i) {
        if (in_single_comment) {
            if (str[i] == '\n') { in_single_comment = false; temp += str[i]; }
        } else if (in_multi_comment) {
            if (str[i] == '*' && i + 1 < str.length() && str[i + 1] == '/') { in_multi_comment = false; ++i; }
        } else if (in_string) {
            temp += str[i];
            if (str[i] == '\\' && i + 1 < str.length()) temp += str[++i];
            else if (str[i] == '"') in_string = false;
        } else {
            if (str[i] == '"') { in_string = true; temp += str[i]; }
            else if (str[i] == '/' && i + 1 < str.length() && str[i + 1] == '/') { in_single_comment = true; ++i; }
            else if (str[i] == '/' && i + 1 < str.length() && str[i + 1] == '*') { in_multi_comment = true; ++i; }
            else temp += str[i];
        }
    }
    str = temp;
    in_string = false;
    for (size_t i = 0; i < str.length(); ++i) {
        if (str[i] == '\\' && i + 1 < str.length()) { i++; continue; }
        if (str[i] == '"') in_string = !in_string;
        else if (!in_string && str[i] == ',') {
            size_t j = i + 1;
            while (j < str.length() && std::isspace(str[j])) j++;
            if (j < str.length() && (str[j] == '}' || str[j] == ']')) str[i] = ' ';
        }
    }
}

// Extrator simples de XML focado no padrão do DSpace
void extrair_xml(const std::string& xml_content, std::map<std::string, std::string>& messages) {
    size_t pos = 0;
    while ((pos = xml_content.find("<message key=\"", pos)) != std::string::npos) {
        pos += 14; 
        size_t key_end = xml_content.find("\">", pos);
        if (key_end == std::string::npos) break;
        std::string key = xml_content.substr(pos, key_end - pos);

        pos = key_end + 2; 
        size_t val_end = xml_content.find("</message>", pos);
        if (val_end == std::string::npos) break;
        std::string val = xml_content.substr(pos, val_end - pos);

        messages[key] = val;
        pos = val_end + 10;
    }
}

// --- ALGORITMO DE FUZZY MATCHING (LEVENSHTEIN) ---

int levenshtein_distance(const std::string& s1, const std::string& s2) {
    size_t len1 = s1.size(), len2 = s2.size();
    std::vector<std::vector<int>> d(len1 + 1, std::vector<int>(len2 + 1));

    for (size_t i = 0; i <= len1; ++i) d[i][0] = i;
    for (size_t j = 0; j <= len2; ++j) d[0][j] = j;

    for (size_t i = 1; i <= len1; ++i) {
        for (size_t j = 1; j <= len2; ++j) {
            int cost = (s1[i - 1] == s2[j - 1]) ? 0 : 1;
            d[i][j] = std::min({ d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost });
        }
    }
    return d[len1][len2];
}

double calcular_similaridade(const std::string& s1, const std::string& s2) {
    int max_len = std::max(s1.length(), s2.length());
    if (max_len == 0) return 1.0;
    int distance = levenshtein_distance(s1, s2);
    return 1.0 - ((double)distance / max_len);
}

//TRANSFORMAR EM LOWERCASE
std::string to_lowercase(const std::string& str) {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}


// --- LÓGICA PRINCIPAL ---

struct ResultadoSimilar {
    std::string xml_key;
    std::string xml_val;
    std::string json_key;
    std::string json_val;
    double score;
};

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc != 3) {
        std::cerr << "Uso: " << argv[0] << " <arquivo.xml> <arquivo.json5>\n";
        return 1;
    }

    try {
        std::string xml_raw = ler_arquivo(argv[1]);
        std::string json_raw = ler_arquivo(argv[2]);

        std::map<std::string, std::string> xml_data; //essa linha é a que extrai o XML e preenche o map com as chaves e valores
        extrair_xml(xml_raw, xml_data);

        // for (auto& pair : xml_data) {
        //     pair.second = to_lowercase(pair.second); // Deixa tudo em lowercase para comparação mais flexível
        // }

        cleanJSON5(json_raw);
        json json_parsed = json::parse(json_raw);
        std::map<std::string, std::string> json_data;
        for (auto& el : json_parsed.items()) { // esse laço serve para extrair as chaves e valores do JSON e preencher o map json_data
            if (el.value().is_string()) {
                json_data[el.key()] = el.value().get<std::string>();
                //json_data[el.key()] = to_lowercase(el.value().get<std::string>());
            }
        }

        // Variáveis de Relatório e Rastreadores
        int total_matches = 0;
        std::vector<ResultadoSimilar> similares;
        std::vector<std::pair<std::string, std::string>> exclusivas_xml; // Estava no XML, faltou no JSON
        std::vector<std::pair<std::string, std::string>> exclusivas_json; // Estava no JSON, não tinha no XML
        std::set<std::string> json_utilizados;

        const double THRESHOLD_SIMILARIDADE = 0.70;

        // Comparação 1: O que tem no XML vs JSON
        for (const auto& xml_pair : xml_data) {
            const std::string& old_val = xml_pair.second;
            bool exact_match = false;
            
            double best_score = 0.0;
            std::string best_json_key = "";
            std::string best_json_val = "";

            for (const auto& json_pair : json_data) {
                const std::string& new_val = json_pair.second;
                
                if (old_val == new_val) {
                    exact_match = true;
                    best_json_key = json_pair.first;
                    best_json_val = new_val;
                    break; 
                }

                double score = calcular_similaridade(old_val, new_val);
                if (score > best_score) {
                    best_score = score;
                    best_json_key = json_pair.first;
                    best_json_val = new_val;
                }
            }

            if (exact_match) {
                total_matches++;
                json_utilizados.insert(best_json_key);
            } else if (best_score >= THRESHOLD_SIMILARIDADE) {
                similares.push_back({xml_pair.first, old_val, best_json_key, best_json_val, best_score});
                json_utilizados.insert(best_json_key); // Marca como utilizado pois é semelhante
            } else {
                // Se não deu match exato nem semelhante, então só existe no XML
                exclusivas_xml.push_back({xml_pair.first, old_val});
            }
        }

        // Comparação 2: Varre o JSON para ver o que sobrou (Nunca foi utilizado/tildado)
        for (const auto& json_pair : json_data) {
            if (json_utilizados.find(json_pair.first) == json_utilizados.end()) {
                exclusivas_json.push_back({json_pair.first, json_pair.second});
            }
        }

        // --- IMPRESSÃO DOS RESULTADOS ---
        std::cout << "========================================================\n";
        std::cout << "         RELATORIO DE MIGRACAO SEMANTICA DSPACE         \n";
        std::cout << "========================================================\n\n";

        std::cout << "[1] TRADUCOES EXATAS ENCONTRADAS: " << total_matches << "\n\n";

        std::cout << "[2] TRADUCOES SEMELHANTES (Revisar manualmente):\n";
        std::cout << std::string(80, '-') << "\n";
        for (const auto& sim : similares) {
            std::cout << "XML  [" << sim.xml_key << "]: " << sim.xml_val << "\n";
            std::cout << "JSON [" << sim.json_key << "]: " << sim.json_val << "\n";
            std::cout << "Similaridade: " << std::fixed << std::setprecision(1) << (sim.score * 100) << "%\n";
            std::cout << std::string(80, '-') << "\n";
        }
        std::cout << "\n";

        std::cout << "[3] EXISTEM NO XML MAS NAO NO JSON5:\n";
        std::cout << std::string(80, '-') << "\n";
        for (const auto& exc_xml : exclusivas_xml) {
            std::cout << "XML [" << exc_xml.first << "]: " << exc_xml.second << "\n";
        }
        std::cout << "\n";

        std::cout << "[4] EXISTEM NO JSON5 MAS NAO NO XML:\n";
        std::cout << std::string(80, '-') << "\n";
        for (const auto& exc_json : exclusivas_json) {
            std::cout << "JSON [" << exc_json.first << "]: " << exc_json.second << "\n";
        }
        std::cout << "\n";

        // --- RESUMO FINAL ---
        std::cout << "========================================================\n";
        std::cout << "[5] RESUMO GERAL DA CONFERENCIA\n";
        std::cout << "========================================================\n";
        std::cout << "-> Numero de traducoes no arquivo XML   : " << xml_data.size() << "\n";
        std::cout << "-> Numero de traducoes no arquivo JSON5 : " << json_data.size() << "\n";
        std::cout << "-> Total de traducoes exatas            : " << total_matches << "\n";
        std::cout << "-> Total de traducoes similares         : " << similares.size() << "\n";
        std::cout << "-> Existem apenas no XML                : " << exclusivas_xml.size() << "\n";
        std::cout << "-> Existem apenas no JSON5              : " << exclusivas_json.size() << "\n";
        std::cout << "========================================================\n";

    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << '\n';
        return 1;
    }

    return 0;
}