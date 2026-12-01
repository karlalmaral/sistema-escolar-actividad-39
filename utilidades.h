#ifndef UTILIDADES_H
#define UTILIDADES_H

#include <cctype>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

class Utilidades {
private:
    Utilidades() = delete;

public:
    struct CampoJson {
        bool esTexto = false;
        std::string texto;
        std::string numero;
    };

    static void saltarEspaciosJson(const std::string &texto, size_t &posicion);
    static void escribirPuntoCodigo(unsigned int puntoCodigo, std::string &salida);
    static bool leerEscapeUnicode(const std::string &texto, size_t &posicion, std::string &salida);
    static bool leerCadenaJson(const std::string &texto, size_t &posicion, std::string &salida);
    static bool leerNumeroJson(const std::string &texto, size_t &posicion, std::string &salida);
    static bool analizarObjetoJson(const std::string &texto, std::map<std::string, CampoJson> &campos, std::string &error);

    template <typename T>
    static std::string listaAJSON(const std::vector<T> &elementos) {
        std::string json = "[";
        for (size_t i = 0; i < elementos.size(); ++i) {
            if (i > 0) {
                json += ",";
            }
            json += elementos[i].aJSON();
        }
        json += "]";
        return json;
    }

    static int valorHexadecimal(char caracter) {
        if (caracter >= '0' && caracter <= '9') return caracter - '0';
        if (caracter >= 'a' && caracter <= 'f') return caracter - 'a' + 10;
        if (caracter >= 'A' && caracter <= 'F') return caracter - 'A' + 10;
        return -1;
    }

    static std::string aMinusculas(const std::string &texto) {
        std::string resultado = texto;
        for (char &caracter : resultado) {
            caracter = static_cast<char>(std::tolower(static_cast<unsigned char>(caracter)));
        }
        return resultado;
    }

    static std::string recortarEspacios(const std::string &texto) {
        size_t inicio = texto.find_first_not_of(" \t");
        if (inicio == std::string::npos) {
            return "";
        }
        size_t fin = texto.find_last_not_of(" \t");
        return texto.substr(inicio, fin - inicio + 1);
    }

    static std::string primeraLinea(const std::string &peticion) {
        size_t fin = peticion.find('\n');
        std::string linea = (fin == std::string::npos) ? peticion : peticion.substr(0, fin);
        if (!linea.empty() && linea.back() == '\r') {
            linea.pop_back();
        }
        return linea;
    }

    static bool decodificarURL(const std::string &entrada, std::string &salida) {
        salida.clear();

        for (size_t i = 0; i < entrada.size(); ++i) {
            unsigned char caracter = static_cast<unsigned char>(entrada[i]);

            if (caracter == '%') {
                if (i + 2 >= entrada.size()) {
                    return false;
                }

                int alto = valorHexadecimal(entrada[i + 1]);
                int bajo = valorHexadecimal(entrada[i + 2]);
                if (alto < 0 || bajo < 0) {
                    return false;
                }

                unsigned char decodificado = static_cast<unsigned char>((alto << 4) | bajo);
                if (decodificado == 0 || decodificado < 0x20 || decodificado == 0x7f) {
                    return false;
                }

                salida.push_back(static_cast<char>(decodificado));
                i += 2;
            } else {
                if (caracter == 0 || caracter < 0x20 || caracter == 0x7f) {
                    return false;
                }
                salida.push_back(static_cast<char>(caracter));
            }
        }

        return true;
    }
};

#endif
