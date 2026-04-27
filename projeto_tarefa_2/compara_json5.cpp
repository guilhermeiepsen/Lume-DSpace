#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <iomanip>
#include "json.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

using json = nlohmann::json;

std::string ler_arquivo(const std::string& caminho) {
    std::ifstream arquivo(caminho); //quando declara uma instancia assim ja faz o fopen do arquivo, e o construtor do ifstream tenta abrir o arquivo especificado pelo caminho. Se o arquivo for aberto com sucesso, o objeto ifstream estará pronto para leitura. Caso contrário, o objeto ifstream estará em um estado de falha, e a função is_open() retornará false.
    if (!arquivo.is_open()) {
        throw std::runtime_error("Nao foi possivel abrir o arquivo: " + caminho);
    }
    std::stringstream buffer; //declara um objeto stringstream chamado buffer. O stringstream é uma classe da biblioteca padrão do C++ que permite manipular strings como se fossem fluxos de entrada/saída. Ele é útil para construir ou processar strings de forma eficiente.
    buffer << arquivo.rdbuf(); //rdbuf() retorna um ponteiro para o buffer interno do arquivo, e o operador "<<" assinala o conteúdo do arquivo para o buffer de stringstream, lendo todo o conteúdo do arquivo de uma vez.
    //std::cout << buffer.str();
    //arquivo.close();
    return buffer.str(); //str() converte o conteúdo do stringstream para uma string normal, que é retornada pela função. O arquivo é automaticamente fechado quando o objeto ifstream sai de escopo, então não é necessário chamar arquivo.close() explicitamente.
}

std::string limitar_tamanho(const std::string& str, size_t max_len = 60) {
    if (str.length() > max_len) {
        return str.substr(0, max_len - 3) + "...";
    }
    return str;
}

void cleanJSON5(std::string& str) {
    bool in_string = false;
    bool in_single_comment = false;
    bool in_multi_comment = false;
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

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc != 3) {
        std::cerr << "Uso correto: " << argv[0] << " <arquivo1.json5> <arquivo2.json5>\n";
        return 1;
    }

    try {
        std::string raw1 = ler_arquivo(argv[1]);
        std::string raw2 = ler_arquivo(argv[2]);

        cleanJSON5(raw1);
        cleanJSON5(raw2);

        json j1 = json::parse(raw1);
        json j2 = json::parse(raw2);

        int total_matches = 0;
        int total_unmatches = 0;

        std::cout << std::left << std::setw(70) << "     ARQUIVO 1" << "     ARQUIVO 2\n";
        std::cout << std::string(130, '-') << "\n";

        // 1. Chaves no Arquivo 1 (checa matches e faltas no Arquivo 2)
        for (auto& el : j1.items()) {
            if (j2.contains(el.key())) {
                total_matches++; // A chave existe em ambos
            } else {
                total_unmatches++; // A chave falta no arquivo 2
                
                std::string valor = el.value().is_string() ? el.value().get<std::string>() : el.value().dump();
                
                // CORREÇÃO: Concatena o número junto com o texto na mesma string ANTES de limitar
                std::string col1_full = std::to_string(total_unmatches) + ". " + el.key() + ": " + "\"" + valor + "\"";
                
                // Limita a string inteira a 65 caracteres
                col1_full = limitar_tamanho(col1_full, 65);

                std::cout << std::left << std::setw(65) << col1_full << "          X\n";
            }
        }

        // 2. Chaves exclusivas do Arquivo 2 (faltam no Arquivo 1)
        for (auto& el : j2.items()) {
            if (!j1.contains(el.key())) {
                total_unmatches++; // A chave falta no arquivo 1
                
                std::string valor = el.value().is_string() ? el.value().get<std::string>() : el.value().dump();
                std::string col2 = el.key() + ": " + "\"" + valor + "\"";
                col2 = limitar_tamanho(col2, 65);
                
                // CORREÇÃO: Montamos a Coluna 1 inteira (Número + X)
                std::string col1_X = std::to_string(total_unmatches) + ".           X";
                
                // O setw(70) agora engloba o "1. X", mantendo o alinhamento perfeitamente cravado em 70 caracteres
                std::cout << std::left << std::setw(70) << col1_X << col2 << "\n";
            }
        }

        // --- RODAPÉ DE RESUMO ---
        std::cout << std::string(130, '-') << "\n";
        std::cout << "RESUMO DA CONFERENCIA:\n";
        std::cout << "-> Total de chaves Arquivo 1 : " << j1.size() << "\n";
        std::cout << "-> Total de chaves Arquivo 2 : " << j2.size() << "\n";
        std::cout << "-> Chaves em comum (Matches) : " << total_matches << "\n";
        std::cout << "-> Chaves ausentes (Unmatches): " << total_unmatches << "\n";
        std::cout << std::string(130, '-') << "\n";

    } catch (const json::parse_error& e) {
        std::cerr << "Erro no parse do JSON: " << e.what() << '\n';
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << '\n';
        return 1;
    }

    return 0;
}