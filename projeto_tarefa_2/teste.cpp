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
    std::ifstream arquivo(caminho); //quando declara uma instancia assim ja faz o fopen do arquivo
    if (!arquivo.is_open()) {
        throw std::runtime_error("Nao foi possivel abrir o arquivo: " + caminho);
    }
    std::stringstream buffer; //
    buffer << arquivo.rdbuf();
    std::cout << buffer.str();
    arquivo.close();
    return buffer.str();
}


int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    ler_arquivo(argv[1]);

    return 0;

}