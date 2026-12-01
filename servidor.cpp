#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <netinet/in.h>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include "base_datos.h"
#include "servidor.h"
#include "utilidades.h"

namespace fs = std::filesystem;

constexpr int PUERTO = 8081;
constexpr int PUERTO_DEMO = 8080;
constexpr size_t LIMITE_CABECERAS = 8192;
constexpr size_t LIMITE_CUERPO = 4096;
constexpr int EDAD_MINIMA = 0;
constexpr int EDAD_MAXIMA = 120;
constexpr const char *RUTA_PUBLICA = "public";
constexpr const char *RUTA_DATOS = "data/sistema.db";
constexpr size_t LONGITUD_USUARIO_MAXIMA = 64;
constexpr size_t LONGITUD_CONTRASENA_MAXIMA = 128;
constexpr int INTENTOS_LOGIN_PERMITIDOS = 3;
constexpr long SEGUNDOS_BLOQUEO_LOGIN = 5 * 60;

AlumnoAcademico::AlumnoAcademico() : nombre(""), edad(0), matricula("") {
}

AlumnoAcademico::AlumnoAcademico(std::string nombre, int edad, std::string matricula)
    : nombre(std::move(nombre)), edad(edad), matricula(std::move(matricula)) {
}

const std::string &AlumnoAcademico::obtenerNombre() const {
    return nombre;
}

int AlumnoAcademico::obtenerEdad() const {
    return edad;
}

const std::string &AlumnoAcademico::obtenerMatricula() const {
    return matricula;
}

void AlumnoAcademico::establecerNombre(const std::string &nombre) {
    this->nombre = nombre;
}

void AlumnoAcademico::establecerEdad(int edad) {
    this->edad = edad;
}

void AlumnoAcademico::establecerMatricula(const std::string &matricula) {
    this->matricula = matricula;
}

void Utilidades::saltarEspaciosJson(const std::string &texto, size_t &posicion) {
    while (posicion < texto.size()) {
        char caracter = texto[posicion];
        if (caracter == ' ' || caracter == '\t' || caracter == '\n' || caracter == '\r') {
            ++posicion;
        } else {
            break;
        }
    }
}

void Utilidades::escribirPuntoCodigo(unsigned int puntoCodigo, std::string &salida) {
    if (puntoCodigo < 0x80) {
        salida.push_back(static_cast<char>(puntoCodigo));
    } else if (puntoCodigo < 0x800) {
        salida.push_back(static_cast<char>(0xC0 | (puntoCodigo >> 6)));
        salida.push_back(static_cast<char>(0x80 | (puntoCodigo & 0x3F)));
    } else if (puntoCodigo < 0x10000) {
        salida.push_back(static_cast<char>(0xE0 | (puntoCodigo >> 12)));
        salida.push_back(static_cast<char>(0x80 | ((puntoCodigo >> 6) & 0x3F)));
        salida.push_back(static_cast<char>(0x80 | (puntoCodigo & 0x3F)));
    } else {
        salida.push_back(static_cast<char>(0xF0 | (puntoCodigo >> 18)));
        salida.push_back(static_cast<char>(0x80 | ((puntoCodigo >> 12) & 0x3F)));
        salida.push_back(static_cast<char>(0x80 | ((puntoCodigo >> 6) & 0x3F)));
        salida.push_back(static_cast<char>(0x80 | (puntoCodigo & 0x3F)));
    }
}

bool Utilidades::leerEscapeUnicode(const std::string &texto, size_t &posicion, std::string &salida) {
    if (posicion + 4 > texto.size()) {
        return false;
    }

    unsigned int valor = 0;
    for (size_t i = 0; i < 4; ++i) {
        int digito = Utilidades::valorHexadecimal(texto[posicion + i]);
        if (digito < 0) {
            return false;
        }
        valor = (valor << 4) | static_cast<unsigned int>(digito);
    }
    posicion += 4;

    if (valor >= 0xD800 && valor <= 0xDBFF) {
        if (posicion + 6 > texto.size() || texto[posicion] != '\\' || texto[posicion + 1] != 'u') {
            return false;
        }
        posicion += 2;

        unsigned int valorBajo = 0;
        for (size_t i = 0; i < 4; ++i) {
            int digito = Utilidades::valorHexadecimal(texto[posicion + i]);
            if (digito < 0) {
                return false;
            }
            valorBajo = (valorBajo << 4) | static_cast<unsigned int>(digito);
        }
        posicion += 4;

        if (valorBajo < 0xDC00 || valorBajo > 0xDFFF) {
            return false;
        }

        unsigned int puntoCodigo = 0x10000 + ((valor - 0xD800) << 10) + (valorBajo - 0xDC00);
        escribirPuntoCodigo(puntoCodigo, salida);
        return true;
    }

    if (valor >= 0xDC00 && valor <= 0xDFFF) {
        return false;
    }

    escribirPuntoCodigo(valor, salida);
    return true;
}

bool Utilidades::leerCadenaJson(const std::string &texto, size_t &posicion, std::string &salida) {
    if (posicion >= texto.size() || texto[posicion] != '"') {
        return false;
    }
    ++posicion;

    salida.clear();
    while (posicion < texto.size()) {
        unsigned char caracter = static_cast<unsigned char>(texto[posicion]);

        if (caracter == '"') {
            ++posicion;
            return true;
        }

        if (caracter == '\\') {
            ++posicion;
            if (posicion >= texto.size()) {
                return false;
            }

            char escape = texto[posicion];
            if (escape == 'u') {
                ++posicion;
                if (!leerEscapeUnicode(texto, posicion, salida)) {
                    return false;
                }
                continue;
            }

            switch (escape) {
                case '"': salida.push_back('"'); break;
                case '\\': salida.push_back('\\'); break;
                case '/': salida.push_back('/'); break;
                case 'b': salida.push_back('\b'); break;
                case 'f': salida.push_back('\f'); break;
                case 'n': salida.push_back('\n'); break;
                case 'r': salida.push_back('\r'); break;
                case 't': salida.push_back('\t'); break;
                default: return false;
            }
            ++posicion;
            continue;
        }

        if (caracter < 0x20) {
            return false;
        }

        salida.push_back(static_cast<char>(caracter));
        ++posicion;
    }

    return false;
}

bool Utilidades::leerNumeroJson(const std::string &texto, size_t &posicion, std::string &salida) {
    size_t inicio = posicion;
    size_t inicioNumero = posicion;

    if (posicion < texto.size() && texto[posicion] == '-') {
        ++posicion;
    }

    if (posicion >= texto.size() || texto[posicion] < '0' || texto[posicion] > '9') {
        posicion = inicioNumero;
        return false;
    }

    if (texto[posicion] == '0') {
        ++posicion;
    } else {
        while (posicion < texto.size() && texto[posicion] >= '0' && texto[posicion] <= '9') {
            ++posicion;
        }
    }

    if (posicion < texto.size() && texto[posicion] == '.') {
        ++posicion;
        if (posicion >= texto.size() || texto[posicion] < '0' || texto[posicion] > '9') {
            posicion = inicioNumero;
            return false;
        }
        while (posicion < texto.size() && texto[posicion] >= '0' && texto[posicion] <= '9') {
            ++posicion;
        }
    }

    if (posicion < texto.size() && (texto[posicion] == 'e' || texto[posicion] == 'E')) {
        ++posicion;
        if (posicion < texto.size() && (texto[posicion] == '+' || texto[posicion] == '-')) {
            ++posicion;
        }
        if (posicion >= texto.size() || texto[posicion] < '0' || texto[posicion] > '9') {
            posicion = inicioNumero;
            return false;
        }
        while (posicion < texto.size() && texto[posicion] >= '0' && texto[posicion] <= '9') {
            ++posicion;
        }
    }

    salida = texto.substr(inicio, posicion - inicio);
    return true;
}

bool Utilidades::analizarObjetoJson(const std::string &texto, std::map<std::string, CampoJson> &campos, std::string &error) {
    size_t posicion = 0;
    saltarEspaciosJson(texto, posicion);

    if (posicion >= texto.size() || texto[posicion] != '{') {
        error = "El cuerpo debe ser un objeto JSON que comience con {";
        return false;
    }
    ++posicion;
    saltarEspaciosJson(texto, posicion);

    if (posicion < texto.size() && texto[posicion] == '}') {
        ++posicion;
    } else {
        while (true) {
            std::string clave;
            if (!leerCadenaJson(texto, posicion, clave)) {
                error = "Se esperaba el nombre de una clave entre comillas dobles";
                return false;
            }

            saltarEspaciosJson(texto, posicion);
            if (posicion >= texto.size() || texto[posicion] != ':') {
                error = "Se esperaba : después de la clave \"" + clave + "\"";
                return false;
            }
            ++posicion;
            saltarEspaciosJson(texto, posicion);

            CampoJson valor;
            if (posicion < texto.size() && texto[posicion] == '"') {
                valor.esTexto = true;
                if (!leerCadenaJson(texto, posicion, valor.texto)) {
                    error = "La cadena del campo \"" + clave + "\" está mal formada";
                    return false;
                }
            } else if (leerNumeroJson(texto, posicion, valor.numero)) {
                valor.esTexto = false;
            } else {
                error = "El valor de \"" + clave + "\" debe ser un texto entre comillas o un número";
                return false;
            }

            if (campos.count(clave) > 0) {
                error = "La clave \"" + clave + "\" aparece más de una vez";
                return false;
            }
            campos[clave] = valor;

            saltarEspaciosJson(texto, posicion);
            if (posicion < texto.size() && texto[posicion] == ',') {
                ++posicion;
                saltarEspaciosJson(texto, posicion);
                if (posicion < texto.size() && texto[posicion] == '}') {
                    error = "Hay una coma de más antes de }";
                    return false;
                }
                continue;
            }
            if (posicion < texto.size() && texto[posicion] == '}') {
                ++posicion;
                break;
            }

            error = "Se esperaba , o } después del campo \"" + clave + "\"";
            return false;
        }
    }

    saltarEspaciosJson(texto, posicion);
    if (posicion != texto.size()) {
        error = "Sobran datos después del objeto JSON";
        return false;
    }

    return true;
}

bool AlumnoAcademico::validarCampos(const std::string &nombre, const std::string &edadTexto, const std::string &matricula,
                           AlumnoAcademico &alumno, std::string &error) {
    if (nombre.find_first_not_of(" \t\r\n") == std::string::npos) {
        error = "El nombre no puede estar vacío";
        return false;
    }
    if (nombre.find('|') != std::string::npos || nombre.find('\n') != std::string::npos || nombre.find('\r') != std::string::npos) {
        error = "El nombre no puede contener el carácter | ni saltos de línea";
        return false;
    }

    if (matricula.find_first_not_of(" \t\r\n") == std::string::npos) {
        error = "La matrícula no puede estar vacía";
        return false;
    }
    if (matricula.find('|') != std::string::npos || matricula.find('\n') != std::string::npos || matricula.find('\r') != std::string::npos) {
        error = "La matrícula no puede contener el carácter | ni saltos de línea";
        return false;
    }

    if (edadTexto.empty() || edadTexto.find_first_not_of("-0123456789") != std::string::npos) {
        error = "La edad debe ser un número entero entre 0 y 120";
        return false;
    }

    errno = 0;
    char *fin = nullptr;
    long edad = std::strtol(edadTexto.c_str(), &fin, 10);
    if (errno == ERANGE || fin == nullptr || *fin != '\0' || edad < EDAD_MINIMA || edad > EDAD_MAXIMA) {
        error = "La edad debe ser un número entero entre 0 y 120";
        return false;
    }

    alumno.nombre = nombre;
    alumno.edad = static_cast<int>(edad);
    alumno.matricula = matricula;
    return true;
}

std::string AlumnoAcademico::aJSON() const {
    std::string json = "{";
    json += "\"nombre\":\"" + RespuestaHTTP::escaparJSON(nombre) + "\",";
    json += "\"edad\":" + std::to_string(edad) + ",";
    json += "\"matricula\":\"" + RespuestaHTTP::escaparJSON(matricula) + "\"";
    json += "}";
    return json;
}

bool AlumnoAcademico::desdeJSON(const std::string &cuerpo, AlumnoAcademico &alumno, std::string &error) {
    std::map<std::string, Utilidades::CampoJson> campos;
    if (!Utilidades::analizarObjetoJson(cuerpo, campos, error)) {
        return false;
    }

    for (const auto &par : campos) {
        if (par.first != "nombre" && par.first != "edad" && par.first != "matricula") {
            error = "La clave \"" + par.first + "\" no está permitida, solo nombre, edad y matricula";
            return false;
        }
    }

    if (campos.find("nombre") == campos.end()) {
        error = "Falta la clave \"nombre\"";
        return false;
    }
    if (campos.find("edad") == campos.end()) {
        error = "Falta la clave \"edad\"";
        return false;
    }
    if (campos.find("matricula") == campos.end()) {
        error = "Falta la clave \"matricula\"";
        return false;
    }

    const Utilidades::CampoJson &valorNombre = campos.find("nombre")->second;
    if (!valorNombre.esTexto) {
        error = "El nombre debe ser un texto entre comillas dobles";
        return false;
    }

    const Utilidades::CampoJson &valorMatricula = campos.find("matricula")->second;
    if (!valorMatricula.esTexto) {
        error = "La matrícula debe ser un texto entre comillas para conservar los ceros iniciales";
        return false;
    }

    const Utilidades::CampoJson &valorEdad = campos.find("edad")->second;
    std::string edadTexto = valorEdad.esTexto ? valorEdad.texto : valorEdad.numero;

    return validarCampos(valorNombre.texto, edadTexto, valorMatricula.texto, alumno, error);
}

Calificacion::Calificacion() : id(0), alumno(""), materia(""), calificacion(0.0), maestro("") {
}

Calificacion::Calificacion(int id, std::string alumno, std::string materia, double calificacion, std::string maestro)
    : id(id), alumno(std::move(alumno)), materia(std::move(materia)), calificacion(calificacion), maestro(std::move(maestro)) {
}

int Calificacion::obtenerId() const { return id; }
const std::string &Calificacion::obtenerAlumno() const { return alumno; }
const std::string &Calificacion::obtenerMateria() const { return materia; }
double Calificacion::obtenerCalificacion() const { return calificacion; }
const std::string &Calificacion::obtenerMaestro() const { return maestro; }

void Calificacion::establecerId(int id) { this->id = id; }
void Calificacion::establecerAlumno(const std::string &alumno) { this->alumno = alumno; }
void Calificacion::establecerMateria(const std::string &materia) { this->materia = materia; }
void Calificacion::establecerCalificacion(double calificacion) { this->calificacion = calificacion; }
void Calificacion::establecerMaestro(const std::string &maestro) { this->maestro = maestro; }

std::string Calificacion::aJSON() const {
    std::ostringstream flujo;
    flujo << std::fixed << std::setprecision(1) << calificacion;
    return "{\"id\":" + std::to_string(id) +
           ",\"alumno\":\"" + RespuestaHTTP::escaparJSON(alumno) + "\"" +
           ",\"materia\":\"" + RespuestaHTTP::escaparJSON(materia) + "\"" +
           ",\"calificacion\":" + flujo.str() +
           ",\"maestro\":\"" + RespuestaHTTP::escaparJSON(maestro) + "\"}";
}

bool Calificacion::desdeJSON(const std::string &cuerpo, const std::string &maestro, Calificacion &salida, std::string &error) {
    std::map<std::string, Utilidades::CampoJson> campos;
    if (!Utilidades::analizarObjetoJson(cuerpo, campos, error)) {
        return false;
    }

    for (const auto &par : campos) {
        if (par.first != "alumno" && par.first != "materia" && par.first != "calificacion") {
            error = "La clave \"" + par.first + "\" no está permitida para una calificación";
            return false;
        }
    }

    auto itAlumno = campos.find("alumno");
    auto itMateria = campos.find("materia");
    auto itCalif = campos.find("calificacion");
    if (itAlumno == campos.end() || itMateria == campos.end() || itCalif == campos.end()) {
        error = "Faltan alumno, materia o calificacion";
        return false;
    }
    if (!itAlumno->second.esTexto || !itMateria->second.esTexto) {
        error = "Alumno y materia deben ser texto";
        return false;
    }

    std::string alumno = Utilidades::recortarEspacios(itAlumno->second.texto);
    std::string materia = Utilidades::recortarEspacios(itMateria->second.texto);
    if (alumno.empty() || materia.empty()) {
        error = "Alumno y materia no pueden estar vacíos";
        return false;
    }

    std::string califTexto = itCalif->second.esTexto ? itCalif->second.texto : itCalif->second.numero;
    if (califTexto.empty()) {
        error = "La calificación es obligatoria";
        return false;
    }

    char *fin = nullptr;
    double valor = std::strtod(califTexto.c_str(), &fin);
    if (fin == califTexto.c_str() || *fin != '\0' || valor < 0.0 || valor > 10.0) {
        error = "La calificación debe ser un número entre 0 y 10";
        return false;
    }

    salida = Calificacion(0, alumno, materia, valor, maestro);
    return true;
}

PeticionHTTP::PeticionHTTP()
    : metodo(""), linea(""), objetivo(""), ruta(""), cabeceras(""), cuerpo(""),
      finCabeceras(std::string::npos), inicioCuerpo(0), longitudCuerpo(0),
      tieneLongitud(false), longitudValida(true) {
}

std::string PeticionHTTP::extraerMetodo(const std::string &linea) {
    std::istringstream flujo(linea);
    std::string metodo;
    flujo >> metodo;
    return metodo;
}

std::string PeticionHTTP::extraerRuta(const std::string &linea) {
    std::istringstream flujo(linea);
    std::string metodo;
    std::string objetivo;
    flujo >> metodo >> objetivo;
    return objetivo;
}

std::string PeticionHTTP::normalizarRuta(std::string objetivo) {
    size_t posicionQuery = objetivo.find('?');
    if (posicionQuery != std::string::npos) {
        objetivo.erase(posicionQuery);
    }

    size_t posicionFragmento = objetivo.find('#');
    if (posicionFragmento != std::string::npos) {
        objetivo.erase(posicionFragmento);
    }

    return objetivo;
}

bool PeticionHTTP::parsear(const std::string &crudo) {
    finCabeceras = crudo.find("\r\n\r\n");
    if (finCabeceras == std::string::npos) {
        return false;
    }

    cabeceras = crudo.substr(0, finCabeceras);
    linea = Utilidades::primeraLinea(cabeceras);
    metodo = extraerMetodo(linea);
    objetivo = extraerRuta(linea);
    ruta = normalizarRuta(objetivo);
    inicioCuerpo = finCabeceras + 4;

    std::string valorLongitud;
    tieneLongitud = obtenerCabecera("Content-Length", valorLongitud);
    if (tieneLongitud) {
        if (valorLongitud.empty() || valorLongitud.find_first_not_of("0123456789") != std::string::npos) {
            longitudValida = false;
        } else if (valorLongitud.size() <= 19) {
            longitudCuerpo = static_cast<size_t>(std::strtoull(valorLongitud.c_str(), nullptr, 10));
        } else {
            longitudCuerpo = std::numeric_limits<size_t>::max();
        }
    }

    return true;
}

void PeticionHTTP::establecerCuerpo(const std::string &cuerpo) {
    this->cuerpo = cuerpo;
}

const std::string &PeticionHTTP::obtenerMetodo() const {
    return metodo;
}

const std::string &PeticionHTTP::obtenerLinea() const {
    return linea;
}

const std::string &PeticionHTTP::obtenerObjetivo() const {
    return objetivo;
}

const std::string &PeticionHTTP::obtenerRuta() const {
    return ruta;
}

const std::string &PeticionHTTP::obtenerCuerpo() const {
    return cuerpo;
}

size_t PeticionHTTP::obtenerInicioCuerpo() const {
    return inicioCuerpo;
}

size_t PeticionHTTP::obtenerLongitudCuerpo() const {
    return longitudCuerpo;
}

bool PeticionHTTP::tieneLongitudCuerpo() const {
    return tieneLongitud;
}

bool PeticionHTTP::longitudCuerpoValida() const {
    return longitudValida;
}

bool PeticionHTTP::obtenerCabecera(const std::string &nombre, std::string &valor) const {
    std::string nombreBuscado = Utilidades::aMinusculas(nombre);
    size_t posicion = 0;

    while (posicion < cabeceras.size()) {
        size_t finLinea = cabeceras.find("\r\n", posicion);
        std::string lineaCabecera = (finLinea == std::string::npos)
            ? cabeceras.substr(posicion)
            : cabeceras.substr(posicion, finLinea - posicion);

        size_t dosPuntos = lineaCabecera.find(':');
        if (dosPuntos != std::string::npos &&
            Utilidades::aMinusculas(Utilidades::recortarEspacios(lineaCabecera.substr(0, dosPuntos))) == nombreBuscado) {
            valor = Utilidades::recortarEspacios(lineaCabecera.substr(dosPuntos + 1));
            return true;
        }

        if (finLinea == std::string::npos) {
            break;
        }
        posicion = finLinea + 2;
    }

    return false;
}

bool PeticionHTTP::esContentTypeJSON() const {
    std::string tipo;
    if (!obtenerCabecera("Content-Type", tipo)) {
        return false;
    }

    size_t finParametros = tipo.find(';');
    std::string tipoBase = Utilidades::recortarEspacios(finParametros == std::string::npos ? tipo : tipo.substr(0, finParametros));
    return Utilidades::aMinusculas(tipoBase) == "application/json";
}

RespuestaHTTP::RespuestaHTTP(std::string estado, std::string tipoMIME, std::string contenido, std::string cabecerasExtra)
    : estado(std::move(estado)), tipoMIME(std::move(tipoMIME)), contenido(std::move(contenido)),
      cabecerasExtra(std::move(cabecerasExtra)) {
}

std::string RespuestaHTTP::serializar() const {
    std::string respuesta = "HTTP/1.1 " + estado + "\r\n";
    respuesta += "Content-Type: " + tipoMIME + "\r\n";
    respuesta += "Content-Length: " + std::to_string(contenido.size()) + "\r\n";
    respuesta += "Connection: close\r\n";
    respuesta += cabecerasExtra;
    respuesta += "\r\n";
    respuesta += contenido;
    return respuesta;
}

RespuestaHTTP RespuestaHTTP::json(const std::string &estado, const std::string &contenido) {
    return RespuestaHTTP(estado, "application/json; charset=utf-8", contenido, "Cache-Control: no-store\r\n");
}

RespuestaHTTP RespuestaHTTP::errorJSON(const std::string &estado, const std::string &mensaje) {
    return json(estado, "{\"ok\":false,\"error\":\"" + escaparJSON(mensaje) + "\"}");
}

RespuestaHTTP RespuestaHTTP::errorHTML(const std::string &estado, const std::string &titulo, const std::string &mensaje) {
    std::string contenido = "<!DOCTYPE html><html lang=\"es\"><head><meta charset=\"UTF-8\">";
    contenido += "<title>" + titulo + "</title></head><body>";
    contenido += "<h1>" + titulo + "</h1><p>" + mensaje + "</p>";
    contenido += "<p><a href=\"/\">Volver al inicio</a></p></body></html>";
    return RespuestaHTTP(estado, "text/html; charset=UTF-8", contenido);
}

std::string RespuestaHTTP::escaparJSON(const std::string &texto) {
    static const char hexadecimal[] = "0123456789abcdef";
    std::string resultado;

    for (unsigned char caracter : texto) {
        switch (caracter) {
            case '"': resultado += "\\\""; break;
            case '\\': resultado += "\\\\"; break;
            case '\n': resultado += "\\n"; break;
            case '\r': resultado += "\\r"; break;
            case '\t': resultado += "\\t"; break;
            default:
                if (caracter < 0x20) {
                    resultado += "\\u00";
                    resultado += hexadecimal[(caracter >> 4) & 0x0f];
                    resultado += hexadecimal[caracter & 0x0f];
                } else {
                    resultado += static_cast<char>(caracter);
                }
        }
    }

    return resultado;
}

Usuario::Usuario(std::string nombre, std::string usuario, std::string contrasena, std::string rol)
    : nombre(std::move(nombre)), usuario(std::move(usuario)), contrasena(std::move(contrasena)), rol(std::move(rol)) {
}

Usuario::~Usuario() {
}

const std::string &Usuario::obtenerNombre() const {
    return nombre;
}

const std::string &Usuario::obtenerUsuario() const {
    return usuario;
}

const std::string &Usuario::obtenerContrasena() const {
    return contrasena;
}

const std::string &Usuario::obtenerRol() const {
    return rol;
}

void Usuario::establecerNombre(const std::string &nombre) {
    this->nombre = nombre;
}

void Usuario::establecerUsuario(const std::string &usuario) {
    this->usuario = usuario;
}

void Usuario::establecerContrasena(const std::string &contrasena) {
    this->contrasena = contrasena;
}

void Usuario::establecerRol(const std::string &rol) {
    this->rol = rol;
}

bool Usuario::esRolValido(const std::string &rol) {
    return rol == "alumno" || rol == "maestro" || rol == "admin" || rol == "bibliotecario";
}

bool Usuario::esValido() const {
    return !nombre.empty() && !usuario.empty() && !contrasena.empty() && esRolValido(rol);
}

std::string Usuario::aJSON() const {
    std::string json = "{";
    json += "\"nombre\":\"" + RespuestaHTTP::escaparJSON(nombre) + "\",";
    json += "\"usuario\":\"" + RespuestaHTTP::escaparJSON(usuario) + "\",";
    json += "\"rol\":\"" + RespuestaHTTP::escaparJSON(rol) + "\"";
    const CamposEspecificos campos = obtenerCamposEspecificos();
    for (const auto &campo : campos) {
        json += ",\"" + RespuestaHTTP::escaparJSON(campo.first) + "\":\"" + RespuestaHTTP::escaparJSON(campo.second) + "\"";
    }
    json += "}";
    return json;
}

std::unique_ptr<Usuario> crearUsuario(const std::string &nombre, const std::string &usuario,
                                      const std::string &contrasena, const std::string &rol,
                                      const CamposEspecificos &campos) {
    std::unique_ptr<Usuario> creado;
    if (rol == "alumno") {
        creado = std::make_unique<Alumno>(nombre, usuario, contrasena);
    } else if (rol == "maestro") {
        creado = std::make_unique<Maestro>(nombre, usuario, contrasena);
    } else if (rol == "admin") {
        creado = std::make_unique<Administrador>(nombre, usuario, contrasena);
    } else if (rol == "bibliotecario") {
        creado = std::make_unique<Bibliotecario>(nombre, usuario, contrasena);
    }
    if (creado) {
        creado->establecerCamposEspecificos(campos);
    }
    return creado;
}

std::unique_ptr<Usuario> crearUsuarioDesdeJSON(const std::string &cuerpo, std::string &error) {
    std::map<std::string, Utilidades::CampoJson> campos;
    if (!Utilidades::analizarObjetoJson(cuerpo, campos, error)) {
        return nullptr;
    }

    const std::vector<std::string> clavesPermitidas = {
        "nombre", "usuario", "contrasena", "rol", "matricula", "carrera", "semestre",
        "especialidad", "numeroEmpleado", "departamento", "nivelAcceso", "codigo", "area"};
    for (const auto &par : campos) {
        bool permitido = false;
        for (const auto &clave : clavesPermitidas) {
            if (par.first == clave) {
                permitido = true;
                break;
            }
        }
        if (!permitido) {
            error = "La clave \"" + par.first + "\" no está permitida para un usuario";
            return nullptr;
        }
        if (!par.second.esTexto) {
            error = "El campo \"" + par.first + "\" debe ser un texto entre comillas dobles";
            return nullptr;
        }
    }

    for (const std::string clave : {"nombre", "usuario", "contrasena", "rol"}) {
        auto encontrado = campos.find(clave);
        if (encontrado == campos.end()) {
            error = "Falta la clave \"" + clave + "\"";
            return nullptr;
        }
    }

    const std::string rol = campos.find("rol")->second.texto;
    if (!Usuario::esRolValido(rol)) {
        error = "El rol debe ser alumno, maestro, admin o bibliotecario";
        return nullptr;
    }

    CamposEspecificos extras;
    for (const auto &par : campos) {
        if (par.first == "nombre" || par.first == "usuario" || par.first == "contrasena" || par.first == "rol") {
            continue;
        }
        extras[par.first] = par.second.texto;
    }

    std::unique_ptr<Usuario> usuario = crearUsuario(campos.find("nombre")->second.texto,
                                                    campos.find("usuario")->second.texto,
                                                    campos.find("contrasena")->second.texto,
                                                    rol,
                                                    extras);
    if (!usuario || !usuario->esValido()) {
        error = "Los campos comunes no pueden estar vacíos y el rol debe ser válido";
        return nullptr;
    }
    return usuario;
}

Alumno::Alumno(std::string nombre, std::string usuario, std::string contrasena,
               std::string matricula, std::string carrera, std::string semestre)
    : Usuario(std::move(nombre), std::move(usuario), std::move(contrasena), "alumno"),
      matricula(std::move(matricula)), carrera(std::move(carrera)), semestre(std::move(semestre)) {
}

const std::string &Alumno::obtenerMatricula() const { return matricula; }
const std::string &Alumno::obtenerCarrera() const { return carrera; }
const std::string &Alumno::obtenerSemestre() const { return semestre; }
void Alumno::establecerMatricula(const std::string &matricula) { this->matricula = matricula; }
void Alumno::establecerCarrera(const std::string &carrera) { this->carrera = carrera; }
void Alumno::establecerSemestre(const std::string &semestre) { this->semestre = semestre; }

std::string Alumno::obtenerMenu() const {
    return "[Menú Alumno]\n"
           "  1. Ver calificaciones\n"
           "  2. Ver materias\n"
           "  3. Ver horario";
}

std::unique_ptr<Usuario> Alumno::clonar() const {
    return std::make_unique<Alumno>(*this);
}

CamposEspecificos Alumno::obtenerCamposEspecificos() const {
    return {{"matricula", matricula}, {"carrera", carrera}, {"semestre", semestre}};
}

void Alumno::establecerCamposEspecificos(const CamposEspecificos &campos) {
    auto it = campos.find("matricula");
    if (it != campos.end()) matricula = it->second;
    it = campos.find("carrera");
    if (it != campos.end()) carrera = it->second;
    it = campos.find("semestre");
    if (it != campos.end()) semestre = it->second;
}

Maestro::Maestro(std::string nombre, std::string usuario, std::string contrasena,
                 std::string especialidad, std::string numeroEmpleado)
    : Usuario(std::move(nombre), std::move(usuario), std::move(contrasena), "maestro"),
      especialidad(std::move(especialidad)), numeroEmpleado(std::move(numeroEmpleado)) {
}

const std::string &Maestro::obtenerEspecialidad() const { return especialidad; }
const std::string &Maestro::obtenerNumeroEmpleado() const { return numeroEmpleado; }
void Maestro::establecerEspecialidad(const std::string &especialidad) { this->especialidad = especialidad; }
void Maestro::establecerNumeroEmpleado(const std::string &numeroEmpleado) { this->numeroEmpleado = numeroEmpleado; }

std::string Maestro::obtenerMenu() const {
    return "[Menú Maestro]\n"
           "  1. Ver mis materias\n"
           "  2. Registrar calificaciones\n"
           "  3. Ver lista de alumnos";
}

std::unique_ptr<Usuario> Maestro::clonar() const {
    return std::make_unique<Maestro>(*this);
}

CamposEspecificos Maestro::obtenerCamposEspecificos() const {
    return {{"especialidad", especialidad}, {"numeroEmpleado", numeroEmpleado}};
}

void Maestro::establecerCamposEspecificos(const CamposEspecificos &campos) {
    auto it = campos.find("especialidad");
    if (it != campos.end()) especialidad = it->second;
    it = campos.find("numeroEmpleado");
    if (it != campos.end()) numeroEmpleado = it->second;
}

Administrador::Administrador(std::string nombre, std::string usuario, std::string contrasena,
                             std::string departamento, std::string nivelAcceso)
    : Usuario(std::move(nombre), std::move(usuario), std::move(contrasena), "admin"),
      departamento(std::move(departamento)), nivelAcceso(std::move(nivelAcceso)) {
}

const std::string &Administrador::obtenerDepartamento() const { return departamento; }
const std::string &Administrador::obtenerNivelAcceso() const { return nivelAcceso; }
void Administrador::establecerDepartamento(const std::string &departamento) { this->departamento = departamento; }
void Administrador::establecerNivelAcceso(const std::string &nivelAcceso) { this->nivelAcceso = nivelAcceso; }

std::string Administrador::obtenerMenu() const {
    return "[Menú Administrador]\n"
           "  1. Gestionar usuarios\n"
           "  2. Ver reportes\n"
           "  3. Configuración del sistema";
}

std::unique_ptr<Usuario> Administrador::clonar() const {
    return std::make_unique<Administrador>(*this);
}

CamposEspecificos Administrador::obtenerCamposEspecificos() const {
    return {{"departamento", departamento}, {"nivelAcceso", nivelAcceso}};
}

void Administrador::establecerCamposEspecificos(const CamposEspecificos &campos) {
    auto it = campos.find("departamento");
    if (it != campos.end()) departamento = it->second;
    it = campos.find("nivelAcceso");
    if (it != campos.end()) nivelAcceso = it->second;
}

Bibliotecario::Bibliotecario(std::string nombre, std::string usuario, std::string contrasena,
                             std::string codigo, std::string area)
    : Usuario(std::move(nombre), std::move(usuario), std::move(contrasena), "bibliotecario"),
      codigo(std::move(codigo)), area(std::move(area)) {
}

const std::string &Bibliotecario::obtenerCodigo() const { return codigo; }
const std::string &Bibliotecario::obtenerArea() const { return area; }
void Bibliotecario::establecerCodigo(const std::string &codigo) { this->codigo = codigo; }
void Bibliotecario::establecerArea(const std::string &area) { this->area = area; }

std::string Bibliotecario::obtenerMenu() const {
    return "[Menú Bibliotecario]\n"
           "  1. Consultar catálogo\n"
           "  2. Registrar préstamo\n"
           "  3. Gestionar devoluciones";
}

std::unique_ptr<Usuario> Bibliotecario::clonar() const {
    return std::make_unique<Bibliotecario>(*this);
}

CamposEspecificos Bibliotecario::obtenerCamposEspecificos() const {
    return {{"codigo", codigo}, {"area", area}};
}

void Bibliotecario::establecerCamposEspecificos(const CamposEspecificos &campos) {
    auto it = campos.find("codigo");
    if (it != campos.end()) codigo = it->second;
    it = campos.find("area");
    if (it != campos.end()) area = it->second;
}

BaseDatosSQL::BaseDatosSQL(const std::string &ruta)
    : db(nullptr), rutaArchivo(ruta), conectada(false) {
}

BaseDatosSQL::~BaseDatosSQL() {
    desconectar();
}

bool BaseDatosSQL::ejecutarSentencia(const char *sql) {
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar sentencia: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    int resultado = sqlite3_step(sentencia);
    sqlite3_finalize(sentencia);
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al ejecutar sentencia: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    return true;
}

bool BaseDatosSQL::crearTablas() {
    static const char *sqlUsuarios =
        "CREATE TABLE IF NOT EXISTS usuarios ("
        " usuario TEXT PRIMARY KEY,"
        " nombre TEXT NOT NULL,"
        " contrasena TEXT NOT NULL,"
        " rol TEXT NOT NULL CHECK (rol IN ('alumno', 'maestro', 'admin', 'bibliotecario')),"
        " matricula TEXT,"
        " carrera TEXT,"
        " semestre TEXT,"
        " especialidad TEXT,"
        " numero_empleado TEXT,"
        " departamento TEXT,"
        " nivel_acceso TEXT,"
        " codigo TEXT,"
        " area TEXT)";
    static const char *sqlAlumnos =
        "CREATE TABLE IF NOT EXISTS alumnos ("
        " matricula TEXT PRIMARY KEY,"
        " nombre TEXT NOT NULL,"
        " edad INTEGER NOT NULL)";

    if (!ejecutarSentencia(sqlUsuarios) || !ejecutarSentencia(sqlAlumnos)) {
        return false;
    }

    const std::vector<const char *> migraciones = {
        "ALTER TABLE usuarios ADD COLUMN matricula TEXT",
        "ALTER TABLE usuarios ADD COLUMN carrera TEXT",
        "ALTER TABLE usuarios ADD COLUMN semestre TEXT",
        "ALTER TABLE usuarios ADD COLUMN especialidad TEXT",
        "ALTER TABLE usuarios ADD COLUMN numero_empleado TEXT",
        "ALTER TABLE usuarios ADD COLUMN departamento TEXT",
        "ALTER TABLE usuarios ADD COLUMN nivel_acceso TEXT",
        "ALTER TABLE usuarios ADD COLUMN codigo TEXT",
        "ALTER TABLE usuarios ADD COLUMN area TEXT"};
    for (const char *sql : migraciones) {
        sqlite3_stmt *sentencia = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
            std::string mensaje = sqlite3_errmsg(db) == nullptr ? "" : sqlite3_errmsg(db);
            if (mensaje.find("duplicate column name") == std::string::npos) {
                std::cerr << "[DB] Error al preparar migración: " << mensaje << std::endl;
                return false;
            }
            continue;
        }
        int resultado = sqlite3_step(sentencia);
        sqlite3_finalize(sentencia);
        if (resultado != SQLITE_DONE) {
            std::string mensaje = sqlite3_errmsg(db) == nullptr ? "" : sqlite3_errmsg(db);
            if (mensaje.find("duplicate column name") == std::string::npos) {
                std::cerr << "[DB] Error al ejecutar migración: " << mensaje << std::endl;
                return false;
            }
        }
    }

    static const char *sqlMigrarUsuarios =
        "CREATE TABLE IF NOT EXISTS usuarios_nueva ("
        " usuario TEXT PRIMARY KEY,"
        " nombre TEXT NOT NULL,"
        " contrasena TEXT NOT NULL,"
        " rol TEXT NOT NULL CHECK (rol IN ('alumno', 'maestro', 'admin', 'bibliotecario')),"
        " matricula TEXT,"
        " carrera TEXT,"
        " semestre TEXT,"
        " especialidad TEXT,"
        " numero_empleado TEXT,"
        " departamento TEXT,"
        " nivel_acceso TEXT,"
        " codigo TEXT,"
        " area TEXT)";
    static const char *sqlCopiarUsuarios =
        "INSERT OR REPLACE INTO usuarios_nueva "
        "(usuario, nombre, contrasena, rol, matricula, carrera, semestre, especialidad, numero_empleado, departamento, nivel_acceso, codigo, area) "
        "SELECT usuario, nombre, contrasena, rol, matricula, carrera, semestre, especialidad, numero_empleado, departamento, nivel_acceso, codigo, area FROM usuarios";
    static const char *sqlEliminarUsuarios = "DROP TABLE usuarios";
    static const char *sqlRenombrarUsuarios = "ALTER TABLE usuarios_nueva RENAME TO usuarios";
    static const char *sqlCalificaciones =
        "CREATE TABLE IF NOT EXISTS calificaciones ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " alumno TEXT NOT NULL,"
        " materia TEXT NOT NULL,"
        " calificacion REAL NOT NULL,"
        " maestro TEXT NOT NULL)";

    if (!(ejecutarSentencia(sqlMigrarUsuarios) && ejecutarSentencia(sqlCopiarUsuarios) &&
          ejecutarSentencia(sqlEliminarUsuarios) && ejecutarSentencia(sqlRenombrarUsuarios) &&
          ejecutarSentencia(sqlCalificaciones))) {
        return false;
    }

    // Sembrar usuarios de ejemplo si la tabla está vacía
    sqlite3_stmt *stmtCount = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM usuarios", -1, &stmtCount, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmtCount) == SQLITE_ROW && sqlite3_column_int(stmtCount, 0) == 0) {
            sqlite3_finalize(stmtCount);
            stmtCount = nullptr;
            guardarUsuario(*crearUsuario("Ana López", "ana_lopez", "1234", "alumno",
                                         {{"matricula", "A001"}, {"carrera", "TI"}, {"semestre", "3"}}));
            guardarUsuario(*crearUsuario("Marta Ruiz", "maestro_ejemplo", "1234", "maestro",
                                         {{"especialidad", "Matemáticas"}, {"numeroEmpleado", "M001"}}));
            guardarUsuario(*crearUsuario("Carlos Admin", "admin_ejemplo", "1234", "admin",
                                         {{"departamento", "Dirección"}, {"nivelAcceso", "total"}}));
            guardarUsuario(*crearUsuario("Bea Biblio", "bea_biblio", "1234", "bibliotecario",
                                         {{"codigo", "B001"}, {"area", "Central"}}));
        }
    }
    if (stmtCount != nullptr) {
        sqlite3_finalize(stmtCount);
    }

    sqlite3_stmt *stmtCalif = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM calificaciones", -1, &stmtCalif, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmtCalif) == SQLITE_ROW && sqlite3_column_int(stmtCalif, 0) == 0) {
            sqlite3_finalize(stmtCalif);
            stmtCalif = nullptr;
            guardarCalificacion(Calificacion(0, "ana_lopez", "Matemáticas", 9.5, "maestro_ejemplo"));
            guardarCalificacion(Calificacion(0, "ana_lopez", "Programación POO", 10.0, "maestro_ejemplo"));
        }
    }
    if (stmtCalif != nullptr) {
        sqlite3_finalize(stmtCalif);
    }

    return true;
}

std::string BaseDatosSQL::columnaTexto(sqlite3_stmt *sentencia, int indice) {
    const unsigned char *valor = sqlite3_column_text(sentencia, indice);
    return valor == nullptr ? "" : reinterpret_cast<const char *>(valor);
}

bool BaseDatosSQL::enlazarTexto(sqlite3_stmt *sentencia, int indice, const std::string &valor) {
    return sqlite3_bind_text(sentencia, indice, valor.c_str(), -1, SQLITE_TRANSIENT) == SQLITE_OK;
}

bool BaseDatosSQL::enlazarEntero(sqlite3_stmt *sentencia, int indice, int valor) {
    return sqlite3_bind_int(sentencia, indice, valor) == SQLITE_OK;
}

std::unique_ptr<Usuario> BaseDatosSQL::usuarioDesdeFila(sqlite3_stmt *sentencia) const {
    CamposEspecificos campos = {
        {"matricula", columnaTexto(sentencia, 4)},
        {"carrera", columnaTexto(sentencia, 5)},
        {"semestre", columnaTexto(sentencia, 6)},
        {"especialidad", columnaTexto(sentencia, 7)},
        {"numeroEmpleado", columnaTexto(sentencia, 8)},
        {"departamento", columnaTexto(sentencia, 9)},
        {"nivelAcceso", columnaTexto(sentencia, 10)},
        {"codigo", columnaTexto(sentencia, 11)},
        {"area", columnaTexto(sentencia, 12)}};
    return crearUsuario(columnaTexto(sentencia, 0), columnaTexto(sentencia, 1),
                        columnaTexto(sentencia, 2), columnaTexto(sentencia, 3), campos);
}

bool BaseDatosSQL::conectar() {
    if (conectada) {
        return true;
    }

    int resultado = sqlite3_open(rutaArchivo.c_str(), &db);
    if (resultado != SQLITE_OK) {
        std::cerr << "[DB] Error al abrir " << rutaArchivo << ": "
                  << (db == nullptr ? sqlite3_errstr(resultado) : sqlite3_errmsg(db)) << std::endl;
        if (db != nullptr) {
            sqlite3_close(db);
            db = nullptr;
        }
        return false;
    }

    conectada = true;
    sqlite3_busy_timeout(db, 3000);
    if (!crearTablas()) {
        desconectar();
        return false;
    }

    std::cout << "[DB] Base de datos lista en " << rutaArchivo << std::endl;
    return true;
}

void BaseDatosSQL::desconectar() {
    if (db != nullptr) {
        if (sqlite3_close(db) != SQLITE_OK) {
            std::cerr << "[DB] Error al cerrar la conexión: " << sqlite3_errmsg(db) << std::endl;
        }
        db = nullptr;
    }
    conectada = false;
}

bool BaseDatosSQL::guardarUsuario(const Usuario &usuario) {
    if (!conectada) {
        return false;
    }

    static const char *sql =
        "INSERT INTO usuarios (usuario, nombre, contrasena, rol, matricula, carrera, semestre, especialidad, numero_empleado, departamento, nivel_acceso, codigo, area) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar el alta de usuario: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    const CamposEspecificos campos = usuario.obtenerCamposEspecificos();
    auto valorCampo = [&campos](const std::string &clave) {
        auto it = campos.find(clave);
        return it == campos.end() ? std::string() : it->second;
    };
    bool enlazado = enlazarTexto(sentencia, 1, usuario.obtenerUsuario()) &&
                    enlazarTexto(sentencia, 2, usuario.obtenerNombre()) &&
                    enlazarTexto(sentencia, 3, usuario.obtenerContrasena()) &&
                    enlazarTexto(sentencia, 4, usuario.obtenerRol()) &&
                    enlazarTexto(sentencia, 5, valorCampo("matricula")) &&
                    enlazarTexto(sentencia, 6, valorCampo("carrera")) &&
                    enlazarTexto(sentencia, 7, valorCampo("semestre")) &&
                    enlazarTexto(sentencia, 8, valorCampo("especialidad")) &&
                    enlazarTexto(sentencia, 9, valorCampo("numeroEmpleado")) &&
                    enlazarTexto(sentencia, 10, valorCampo("departamento")) &&
                    enlazarTexto(sentencia, 11, valorCampo("nivelAcceso")) &&
                    enlazarTexto(sentencia, 12, valorCampo("codigo")) &&
                    enlazarTexto(sentencia, 13, valorCampo("area"));
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al guardar usuario: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

bool BaseDatosSQL::actualizarUsuario(const Usuario &usuario) {
    if (!conectada) {
        return false;
    }

    static const char *sql =
        "UPDATE usuarios SET nombre = ?, contrasena = ?, rol = ?, matricula = ?, carrera = ?, semestre = ?, "
        "especialidad = ?, numero_empleado = ?, departamento = ?, nivel_acceso = ?, codigo = ?, area = ? WHERE usuario = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la actualización de usuario: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    const CamposEspecificos campos = usuario.obtenerCamposEspecificos();
    auto valorCampo = [&campos](const std::string &clave) {
        auto it = campos.find(clave);
        return it == campos.end() ? std::string() : it->second;
    };
    bool enlazado = enlazarTexto(sentencia, 1, usuario.obtenerNombre()) &&
                    enlazarTexto(sentencia, 2, usuario.obtenerContrasena()) &&
                    enlazarTexto(sentencia, 3, usuario.obtenerRol()) &&
                    enlazarTexto(sentencia, 4, valorCampo("matricula")) &&
                    enlazarTexto(sentencia, 5, valorCampo("carrera")) &&
                    enlazarTexto(sentencia, 6, valorCampo("semestre")) &&
                    enlazarTexto(sentencia, 7, valorCampo("especialidad")) &&
                    enlazarTexto(sentencia, 8, valorCampo("numeroEmpleado")) &&
                    enlazarTexto(sentencia, 9, valorCampo("departamento")) &&
                    enlazarTexto(sentencia, 10, valorCampo("nivelAcceso")) &&
                    enlazarTexto(sentencia, 11, valorCampo("codigo")) &&
                    enlazarTexto(sentencia, 12, valorCampo("area")) &&
                    enlazarTexto(sentencia, 13, usuario.obtenerUsuario());
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al actualizar usuario: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

bool BaseDatosSQL::eliminarUsuario(const std::string &usuario) {
    if (!conectada) {
        return false;
    }

    static const char *sql = "DELETE FROM usuarios WHERE usuario = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la baja de usuario: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    bool enlazado = enlazarTexto(sentencia, 1, usuario);
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al eliminar usuario: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

std::unique_ptr<Usuario> BaseDatosSQL::buscarUsuario(const std::string &usuario) {
    if (!conectada) {
        return nullptr;
    }

    static const char *sql =
        "SELECT nombre, usuario, contrasena, rol, matricula, carrera, semestre, especialidad, numero_empleado, departamento, nivel_acceso, codigo, area "
        "FROM usuarios WHERE usuario = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la búsqueda de usuario: " << sqlite3_errmsg(db) << std::endl;
        return nullptr;
    }

    if (!enlazarTexto(sentencia, 1, usuario)) {
        sqlite3_finalize(sentencia);
        return nullptr;
    }

    std::unique_ptr<Usuario> resultado;
    if (sqlite3_step(sentencia) == SQLITE_ROW) {
        resultado = usuarioDesdeFila(sentencia);
    }
    sqlite3_finalize(sentencia);
    return resultado;
}

std::vector<std::unique_ptr<Usuario>> BaseDatosSQL::listarUsuarios() {
    std::vector<std::unique_ptr<Usuario>> lista;
    if (!conectada) {
        return lista;
    }

    static const char *sql =
        "SELECT nombre, usuario, contrasena, rol, matricula, carrera, semestre, especialidad, numero_empleado, departamento, nivel_acceso, codigo, area "
        "FROM usuarios ORDER BY usuario";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar el listado de usuarios: " << sqlite3_errmsg(db) << std::endl;
        return lista;
    }

    while (sqlite3_step(sentencia) == SQLITE_ROW) {
        if (auto usuario = usuarioDesdeFila(sentencia)) {
            lista.push_back(std::move(usuario));
        }
    }
    sqlite3_finalize(sentencia);
    return lista;
}

bool BaseDatosSQL::existeUsuario(const std::string &usuario) {
    if (!conectada) {
        return false;
    }

    static const char *sql = "SELECT COUNT(*) FROM usuarios WHERE usuario = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la comprobación de usuario: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    if (!enlazarTexto(sentencia, 1, usuario)) {
        sqlite3_finalize(sentencia);
        return false;
    }

    bool existe = sqlite3_step(sentencia) == SQLITE_ROW && sqlite3_column_int(sentencia, 0) > 0;
    sqlite3_finalize(sentencia);
    return existe;
}

bool BaseDatosSQL::guardarCalificacion(const Calificacion &calificacion) {
    if (!conectada) {
        return false;
    }

    static const char *sql =
        "INSERT INTO calificaciones (alumno, materia, calificacion, maestro) VALUES (?, ?, ?, ?)";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar alta de calificación: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    bool enlazado = enlazarTexto(sentencia, 1, calificacion.obtenerAlumno()) &&
                    enlazarTexto(sentencia, 2, calificacion.obtenerMateria()) &&
                    sqlite3_bind_double(sentencia, 3, calificacion.obtenerCalificacion()) == SQLITE_OK &&
                    enlazarTexto(sentencia, 4, calificacion.obtenerMaestro());
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al guardar calificación: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

std::vector<Calificacion> BaseDatosSQL::listarCalificaciones(const std::string &filtroAlumno) {
    std::vector<Calificacion> lista;
    if (!conectada) {
        return lista;
    }

    const bool conFiltro = !filtroAlumno.empty();
    const char *sql = conFiltro
        ? "SELECT id, alumno, materia, calificacion, maestro FROM calificaciones WHERE alumno = ? ORDER BY id"
        : "SELECT id, alumno, materia, calificacion, maestro FROM calificaciones ORDER BY id";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar listado de calificaciones: " << sqlite3_errmsg(db) << std::endl;
        return lista;
    }

    if (conFiltro && !enlazarTexto(sentencia, 1, filtroAlumno)) {
        sqlite3_finalize(sentencia);
        return lista;
    }

    while (sqlite3_step(sentencia) == SQLITE_ROW) {
        lista.emplace_back(
            sqlite3_column_int(sentencia, 0),
            columnaTexto(sentencia, 1),
            columnaTexto(sentencia, 2),
            sqlite3_column_double(sentencia, 3),
            columnaTexto(sentencia, 4));
    }
    sqlite3_finalize(sentencia);
    return lista;
}

bool BaseDatosSQL::guardarAlumno(const AlumnoAcademico &alumno) {
    if (!conectada) {
        return false;
    }

    static const char *sql =
        "INSERT INTO alumnos (matricula, nombre, edad) VALUES (?, ?, ?)";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar el alta de alumno: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    bool enlazado = enlazarTexto(sentencia, 1, alumno.obtenerMatricula()) &&
                    enlazarTexto(sentencia, 2, alumno.obtenerNombre()) &&
                    enlazarEntero(sentencia, 3, alumno.obtenerEdad());
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al guardar alumno: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

bool BaseDatosSQL::actualizarAlumno(const AlumnoAcademico &alumno) {
    if (!conectada) {
        return false;
    }

    static const char *sql = "UPDATE alumnos SET nombre = ?, edad = ? WHERE matricula = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la actualización de alumno: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    bool enlazado = enlazarTexto(sentencia, 1, alumno.obtenerNombre()) &&
                    enlazarEntero(sentencia, 2, alumno.obtenerEdad()) &&
                    enlazarTexto(sentencia, 3, alumno.obtenerMatricula());
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al actualizar alumno: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

bool BaseDatosSQL::eliminarAlumno(const std::string &matricula) {
    if (!conectada) {
        return false;
    }

    static const char *sql = "DELETE FROM alumnos WHERE matricula = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la baja de alumno: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    bool enlazado = enlazarTexto(sentencia, 1, matricula);
    int resultado = enlazado ? sqlite3_step(sentencia) : SQLITE_MISUSE;
    if (resultado != SQLITE_DONE) {
        std::cerr << "[DB] Error al eliminar alumno: " << sqlite3_errmsg(db) << std::endl;
    }
    sqlite3_finalize(sentencia);
    return resultado == SQLITE_DONE;
}

AlumnoAcademico BaseDatosSQL::buscarAlumno(const std::string &matricula) {
    AlumnoAcademico resultado;
    if (!conectada) {
        return resultado;
    }

    static const char *sql = "SELECT nombre, edad, matricula FROM alumnos WHERE matricula = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la búsqueda de alumno: " << sqlite3_errmsg(db) << std::endl;
        return resultado;
    }

    if (!enlazarTexto(sentencia, 1, matricula)) {
        sqlite3_finalize(sentencia);
        return resultado;
    }

    if (sqlite3_step(sentencia) == SQLITE_ROW) {
        resultado.establecerNombre(columnaTexto(sentencia, 0));
        resultado.establecerEdad(sqlite3_column_int(sentencia, 1));
        resultado.establecerMatricula(columnaTexto(sentencia, 2));
    }
    sqlite3_finalize(sentencia);
    return resultado;
}

std::vector<AlumnoAcademico> BaseDatosSQL::listarAlumnos() {
    std::vector<AlumnoAcademico> lista;
    if (!conectada) {
        return lista;
    }

    static const char *sql = "SELECT nombre, edad, matricula FROM alumnos ORDER BY matricula";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar el listado de alumnos: " << sqlite3_errmsg(db) << std::endl;
        return lista;
    }

    while (sqlite3_step(sentencia) == SQLITE_ROW) {
        AlumnoAcademico alumno;
        alumno.establecerNombre(columnaTexto(sentencia, 0));
        alumno.establecerEdad(sqlite3_column_int(sentencia, 1));
        alumno.establecerMatricula(columnaTexto(sentencia, 2));
        lista.push_back(std::move(alumno));
    }
    sqlite3_finalize(sentencia);
    return lista;
}

bool BaseDatosSQL::existeAlumno(const std::string &matricula) {
    if (!conectada) {
        return false;
    }

    static const char *sql = "SELECT COUNT(*) FROM alumnos WHERE matricula = ?";
    sqlite3_stmt *sentencia = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &sentencia, nullptr) != SQLITE_OK) {
        std::cerr << "[DB] Error al preparar la comprobación de alumno: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    if (!enlazarTexto(sentencia, 1, matricula)) {
        sqlite3_finalize(sentencia);
        return false;
    }

    bool existe = sqlite3_step(sentencia) == SQLITE_ROW && sqlite3_column_int(sentencia, 0) > 0;
    sqlite3_finalize(sentencia);
    return existe;
}

bool BaseDatosEnMemoria::conectar() {
    return true;
}

void BaseDatosEnMemoria::desconectar() {
}

bool BaseDatosEnMemoria::guardarUsuario(const Usuario &usuario) {
    if (usuario.obtenerUsuario().empty() || usuarios.count(usuario.obtenerUsuario()) > 0) {
        return false;
    }
    usuarios[usuario.obtenerUsuario()] = usuario.clonar();
    return true;
}

bool BaseDatosEnMemoria::actualizarUsuario(const Usuario &usuario) {
    auto posicion = usuarios.find(usuario.obtenerUsuario());
    if (posicion == usuarios.end()) {
        return false;
    }
    posicion->second = usuario.clonar();
    return true;
}

bool BaseDatosEnMemoria::eliminarUsuario(const std::string &usuario) {
    return usuarios.erase(usuario) > 0;
}

std::unique_ptr<Usuario> BaseDatosEnMemoria::buscarUsuario(const std::string &usuario) {
    auto posicion = usuarios.find(usuario);
    return posicion == usuarios.end() ? nullptr : posicion->second->clonar();
}

std::vector<std::unique_ptr<Usuario>> BaseDatosEnMemoria::listarUsuarios() {
    std::vector<std::unique_ptr<Usuario>> lista;
    lista.reserve(usuarios.size());
    for (const auto &entrada : usuarios) {
        lista.push_back(entrada.second->clonar());
    }
    return lista;
}

bool BaseDatosEnMemoria::existeUsuario(const std::string &usuario) {
    return usuarios.count(usuario) > 0;
}

bool BaseDatosEnMemoria::guardarAlumno(const AlumnoAcademico &alumno) {
    if (alumno.obtenerMatricula().empty() || alumnos.count(alumno.obtenerMatricula()) > 0) {
        return false;
    }
    alumnos[alumno.obtenerMatricula()] = alumno;
    return true;
}

bool BaseDatosEnMemoria::actualizarAlumno(const AlumnoAcademico &alumno) {
    auto posicion = alumnos.find(alumno.obtenerMatricula());
    if (posicion == alumnos.end()) {
        return false;
    }
    posicion->second = alumno;
    return true;
}

bool BaseDatosEnMemoria::eliminarAlumno(const std::string &matricula) {
    return alumnos.erase(matricula) > 0;
}

AlumnoAcademico BaseDatosEnMemoria::buscarAlumno(const std::string &matricula) {
    auto posicion = alumnos.find(matricula);
    return posicion == alumnos.end() ? AlumnoAcademico() : posicion->second;
}

std::vector<AlumnoAcademico> BaseDatosEnMemoria::listarAlumnos() {
    std::vector<AlumnoAcademico> lista;
    lista.reserve(alumnos.size());
    for (const auto &entrada : alumnos) {
        lista.push_back(entrada.second);
    }
    return lista;
}

bool BaseDatosEnMemoria::existeAlumno(const std::string &matricula) {
    return alumnos.count(matricula) > 0;
}

bool BaseDatosEnMemoria::guardarCalificacion(const Calificacion &calificacion) {
    Calificacion copia = calificacion;
    copia.establecerId(siguienteIdCalificacion++);
    calificaciones.push_back(std::move(copia));
    return true;
}

std::vector<Calificacion> BaseDatosEnMemoria::listarCalificaciones(const std::string &filtroAlumno) {
    if (filtroAlumno.empty()) {
        return calificaciones;
    }
    std::vector<Calificacion> resultado;
    for (const auto &c : calificaciones) {
        if (c.obtenerAlumno() == filtroAlumno) {
            resultado.push_back(c);
        }
    }
    return resultado;
}

Servidor::Servidor(int puerto, const std::string &carpetaPublica,
                   std::unique_ptr<IBaseDatos> baseDatos, std::string nombreBaseDatos)
    : puerto(puerto), socketServidor(-1), carpetaPublica(carpetaPublica),
      nombreBaseDatos(std::move(nombreBaseDatos)), raizPublica(),
      baseDatos(std::move(baseDatos)), activo(true) {
    preparar();
}

Servidor::~Servidor() {
    detener();
}

void Servidor::preparar() {
    cargarPermisos();

    std::error_code errorRaiz;
    raizPublica = fs::canonical(carpetaPublica, errorRaiz);
    if (errorRaiz) {
        throw std::runtime_error("no se pudo resolver el directorio public/: " + errorRaiz.message());
    }
    if (!fs::is_directory(raizPublica, errorRaiz) || errorRaiz) {
        throw std::runtime_error("public/ no es un directorio válido");
    }

    fs::path directorioDatos = fs::path(nombreBaseDatos).parent_path();
    if (!directorioDatos.empty()) {
        std::error_code errorDirectorio;
        fs::create_directories(directorioDatos, errorDirectorio);
        if (errorDirectorio && !fs::is_directory(directorioDatos, errorDirectorio)) {
            throw std::runtime_error("no se pudo crear el directorio " + directorioDatos.string() + "/: " + errorDirectorio.message());
        }
    }
}

void Servidor::detener() {
    activo.store(false);
    if (socketServidor >= 0) {
        shutdown(socketServidor, SHUT_RDWR);
        close(socketServidor);
        socketServidor = -1;
    }
}

bool Servidor::crearSocket() {
    socketServidor = socket(AF_INET, SOCK_STREAM, 0);
    if (socketServidor < 0) {
        std::cerr << "Error al crear el socket" << std::endl;
        socketServidor = -1;
        return false;
    }

    int opcion = 1;
    if (setsockopt(socketServidor, SOL_SOCKET, SO_REUSEADDR, &opcion, sizeof(opcion)) < 0) {
        std::cerr << "Error al configurar SO_REUSEADDR" << std::endl;
        close(socketServidor);
        socketServidor = -1;
        return false;
    }

    struct sockaddr_in direccionServidor;
    memset(&direccionServidor, 0, sizeof(direccionServidor));
    direccionServidor.sin_family = AF_INET;
    direccionServidor.sin_addr.s_addr = INADDR_ANY;
    direccionServidor.sin_port = htons(static_cast<uint16_t>(puerto));

    if (bind(socketServidor, (struct sockaddr *)&direccionServidor, sizeof(direccionServidor)) < 0) {
        std::cerr << "Error al enlazar el socket al puerto " << puerto << std::endl;
        close(socketServidor);
        socketServidor = -1;
        return false;
    }

    if (listen(socketServidor, 10) < 0) {
        std::cerr << "Error al escuchar conexiones" << std::endl;
        close(socketServidor);
        socketServidor = -1;
        return false;
    }

    return true;
}

void Servidor::imprimirInicio() const {
    std::cout << "=== SERVIDOR WEB INICIADO ===" << std::endl;
    std::cout << "Escuchando en http://localhost:" << puerto << std::endl;
    std::cout << "Sirviendo archivos desde: " << raizPublica.string() << std::endl;
    std::cout << "Base de datos: " << nombreBaseDatos << std::endl;
    std::cout << "Presiona Ctrl+C para detener" << std::endl;
    std::cout << "=============================" << std::endl;
}

bool Servidor::aceptarCliente(int clienteSocket, const sockaddr_in &direccionCliente) {
    if (clienteSocket < 0) {
        if (errno == EINTR) {
            return false;
        }
        std::cerr << "Error al aceptar conexión" << std::endl;
        return false;
    }

    std::cout << "\n[CONEXIÓN] Cliente conectado desde: " << inet_ntoa(direccionCliente.sin_addr) << std::endl;
    return true;
}

void Servidor::atenderCliente(int clienteSocket) {
    std::string peticionCruda;
    size_t finCabeceras = std::string::npos;
    if (!leerPeticionCompleta(clienteSocket, peticionCruda, finCabeceras)) {
        return;
    }

    PeticionHTTP peticion;
    if (!peticion.parsear(peticionCruda)) {
        enviarErrorHTML(clienteSocket, "400 Bad Request", "400 - Petición inválida", "No se pudo interpretar la petición HTTP.");
        return;
    }

    std::cout << "[PETICIÓN HTTP] " << peticion.obtenerLinea() << std::endl;
    if (validarPeticion(clienteSocket, peticion, peticionCruda)) {
        enrutar(clienteSocket, peticion);
    }
}

bool Servidor::leerPeticionCompleta(int cliente, std::string &peticion, size_t &finCabeceras) const {
    finCabeceras = std::string::npos;

    while (true) {
        finCabeceras = peticion.find("\r\n\r\n");
        if (finCabeceras != std::string::npos) {
            return true;
        }

        if (peticion.size() >= LIMITE_CABECERAS) {
            enviarErrorHTML(cliente, "431 Request Header Fields Too Large", "431 - Cabeceras demasiado grandes",
                            "Las cabeceras de la petición superan el límite de 8192 bytes.");
            return false;
        }

        char buffer[1024];
        ssize_t bytesRecibidos = recv(cliente, buffer, sizeof(buffer), 0);
        if (bytesRecibidos < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (bytesRecibidos == 0) {
            return false;
        }
        peticion.append(buffer, static_cast<size_t>(bytesRecibidos));
    }
}

bool Servidor::validarPeticion(int cliente, PeticionHTTP &peticion, std::string &peticionCruda) const {
    if (peticion.obtenerMetodo().empty() || peticion.obtenerObjetivo().empty()) {
        enviarErrorHTML(cliente, "400 Bad Request", "400 - Petición inválida", "No se pudo interpretar la petición HTTP.");
        return false;
    }
    if (!peticion.longitudCuerpoValida()) {
        enviarErrorHTML(cliente, "400 Bad Request", "400 - Petición inválida", "El valor de la cabecera Content-Length no es válido.");
        return false;
    }
    if ((peticion.obtenerMetodo() == "POST" || peticion.obtenerMetodo() == "PUT") && !peticion.tieneLongitudCuerpo()) {
        if (peticion.obtenerMetodo() == "POST" && peticion.obtenerRuta() == "/api/logout") {
            peticion.establecerCuerpo("");
            return true;
        }
        enviarErrorHTML(cliente, "411 Length Required", "411 - Longitud requerida",
                        "Las peticiones POST y PUT deben incluir la cabecera Content-Length.");
        return false;
    }
    if (peticion.obtenerLongitudCuerpo() > LIMITE_CUERPO) {
        enviarErrorHTML(cliente, "413 Payload Too Large", "413 - Cuerpo demasiado grande", "El cuerpo de la petición supera el límite de 4096 bytes.");
        return false;
    }
    if (!leerCuerpo(cliente, peticionCruda, peticion.obtenerInicioCuerpo(), peticion.obtenerLongitudCuerpo())) {
        enviarErrorHTML(cliente, "400 Bad Request", "400 - Petición incompleta", "La conexión se cerró antes de recibir el cuerpo completo.");
        return false;
    }

    peticion.establecerCuerpo(peticionCruda.substr(peticion.obtenerInicioCuerpo(), peticion.obtenerLongitudCuerpo()));
    return true;
}

bool Servidor::leerCuerpo(int cliente, std::string &peticion, size_t inicioCuerpo, size_t longitudCuerpo) const {
    while (peticion.size() < inicioCuerpo + longitudCuerpo) {
        char buffer[1024];
        ssize_t bytesRecibidos = recv(cliente, buffer, sizeof(buffer), 0);
        if (bytesRecibidos < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (bytesRecibidos == 0) {
            return false;
        }
        peticion.append(buffer, static_cast<size_t>(bytesRecibidos));
    }
    return true;
}

void Servidor::enviarTodo(int cliente, const char *datos, size_t longitud) {
    size_t enviado = 0;

    while (enviado < longitud) {
        ssize_t bytes = send(cliente, datos + enviado, longitud - enviado, MSG_NOSIGNAL);
        if (bytes < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (bytes == 0) {
            break;
        }
        enviado += static_cast<size_t>(bytes);
    }
}

void Servidor::enviar(int cliente, const RespuestaHTTP &respuesta) const {
    std::string serializada = respuesta.serializar();
    enviarTodo(cliente, serializada.data(), serializada.size());
}

void Servidor::enviarErrorHTML(int cliente, const std::string &estado, const std::string &titulo, const std::string &mensaje) const {
    enviar(cliente, RespuestaHTTP::errorHTML(estado, titulo, mensaje));
    std::cout << "[RESPUESTA] " << estado << std::endl;
}

void Servidor::enviarErrorJSON(int cliente, const std::string &estado, const std::string &mensaje) const {
    enviar(cliente, RespuestaHTTP::errorJSON(estado, mensaje));
    std::cout << "[RESPUESTA] " << estado << " - " << mensaje << std::endl;
}

void Servidor::responderMetodoNoPermitido(int cliente) const {
    enviarErrorJSON(cliente, "405 Method Not Allowed", "Método no permitido");
}

RespuestaHTTP Servidor::respuestaJSONConCookie(const std::string &estado, const std::string &contenido,
                                                const std::string &setCookie) {
    return RespuestaHTTP(estado, "application/json; charset=utf-8", contenido,
                         "Cache-Control: no-store\r\nSet-Cookie: " + setCookie + "\r\n");
}

void Servidor::enrutar(int cliente, const PeticionHTTP &peticion) {
    if (peticion.obtenerMetodo() == "GET") {
        procesarGET(cliente, peticion);
    } else if (peticion.obtenerMetodo() == "POST") {
        procesarPOST(cliente, peticion);
    } else if (peticion.obtenerMetodo() == "PUT") {
        procesarPUT(cliente, peticion);
    } else if (peticion.obtenerMetodo() == "DELETE") {
        procesarDELETE(cliente, peticion);
    } else {
        enviarErrorHTML(cliente, "405 Method Not Allowed", "405 - Método no permitido",
                        "Solo se permiten los métodos GET, POST, PUT y DELETE.");
    }
}

void Servidor::procesarGET(int cliente, const PeticionHTTP &peticion) {
    if (peticion.obtenerRuta() == "/api/login" || peticion.obtenerRuta() == "/api/logout") {
        responderMetodoNoPermitido(cliente);
        return;
    }

    if (peticion.obtenerRuta().rfind("/api/", 0) == 0) {
        std::cout << "[API] GET " << peticion.obtenerRuta() << std::endl;
        manejarAPI(cliente, peticion);
    } else {
        servirArchivo(cliente, peticion);
    }
}

void Servidor::procesarPOST(int cliente, const PeticionHTTP &peticion) {
    if (peticion.obtenerRuta() != "/api/alumnos" && peticion.obtenerRuta() != "/api/usuarios" &&
        peticion.obtenerRuta() != "/api/calificaciones" &&
        peticion.obtenerRuta() != "/api/login" && peticion.obtenerRuta() != "/api/logout") {
        enviarErrorHTML(cliente, "405 Method Not Allowed", "405 - Método no permitido",
                        "El método POST solo está permitido en /api/alumnos, /api/usuarios, /api/calificaciones, /api/login o /api/logout.");
        return;
    }

    std::cout << "[API] POST " << peticion.obtenerRuta() << " (" << peticion.obtenerCuerpo().size() << " bytes recibidos)" << std::endl;
    manejarAPI(cliente, peticion);
}

void Servidor::procesarPUT(int cliente, const PeticionHTTP &peticion) {
    if (peticion.obtenerRuta() == "/api/login" || peticion.obtenerRuta() == "/api/logout") {
        responderMetodoNoPermitido(cliente);
        return;
    }

    if (peticion.obtenerRuta() != "/api/usuarios" && peticion.obtenerRuta().rfind("/api/alumnos/", 0) != 0) {
        enviarErrorHTML(cliente, "405 Method Not Allowed", "405 - Método no permitido",
                        "El método PUT solo está permitido en /api/alumnos/{matricula} o /api/usuarios.");
        return;
    }

    std::cout << "[API] PUT " << peticion.obtenerRuta() << " (" << peticion.obtenerCuerpo().size() << " bytes recibidos)" << std::endl;
    manejarAPI(cliente, peticion);
}

void Servidor::procesarDELETE(int cliente, const PeticionHTTP &peticion) {
    if (peticion.obtenerRuta() == "/api/login" || peticion.obtenerRuta() == "/api/logout") {
        responderMetodoNoPermitido(cliente);
        return;
    }

    if (peticion.obtenerRuta() != "/api/eliminarUsuario" &&
        peticion.obtenerRuta().rfind("/api/alumnos/", 0) != 0 &&
        peticion.obtenerRuta().rfind("/api/usuarios/", 0) != 0) {
        enviarErrorHTML(cliente, "405 Method Not Allowed", "405 - Método no permitido",
                        "El método DELETE solo está permitido en /api/alumnos/{matricula}, /api/usuarios/{usuario} o /api/eliminarUsuario.");
        return;
    }

    manejarAPI(cliente, peticion);
}

void Servidor::cargarPermisos() {
    auto add = [this](const std::string &ruta, const std::string &metodo, std::initializer_list<std::string> roles) {
        permisos[{ruta, metodo}] = std::set<std::string>(roles);
    };

    permisos.clear();
    add("/api/perfil",          "GET",    {"admin", "maestro", "alumno", "bibliotecario"});
    add("/api/menus",           "GET",    {"admin", "maestro", "alumno", "bibliotecario"});
    add("/api/eliminarUsuario", "DELETE", {"admin"});
    add("/api/usuarios",        "GET",    {"admin"});
    add("/api/usuarios",        "POST",   {"admin"});
    add("/api/usuarios",        "PUT",    {"admin"});
    add("/api/usuarios/*",      "GET",    {"admin"});
    add("/api/usuarios/*",      "PUT",    {"admin"});
    add("/api/usuarios/*",      "DELETE", {"admin"});
    add("/api/calificaciones",  "GET",    {"admin", "maestro", "alumno"});
    add("/api/calificaciones",  "POST",   {"admin", "maestro"});
    add("/api/alumnos",         "GET",    {"admin", "maestro"});
    add("/api/alumnos/*",       "GET",    {"admin", "maestro"});
    add("/api/alumnos",         "POST",   {"admin", "maestro"});
    add("/api/alumnos/*",       "PUT",    {"admin", "maestro"});
    add("/api/alumnos/*",       "DELETE", {"admin"});
}

bool Servidor::autorizado(const std::string &ruta, const std::string &metodo, const std::string &rol) const {
    auto it = permisos.find({ruta, metodo});
    if (it != permisos.end()) {
        return it->second.count(rol) > 0;
    }

    if (ruta.rfind("/api/usuarios/", 0) == 0 && ruta.size() > std::string("/api/usuarios/").size()) {
        auto itPat = permisos.find({"/api/usuarios/*", metodo});
        if (itPat != permisos.end()) {
            return itPat->second.count(rol) > 0;
        }
    }

    if (ruta.rfind("/api/alumnos/", 0) == 0 && ruta.size() > std::string("/api/alumnos/").size()) {
        auto itPat = permisos.find({"/api/alumnos/*", metodo});
        if (itPat != permisos.end()) {
            return itPat->second.count(rol) > 0;
        }
    }

    // Denegar por defecto si la ruta no está registrada en la matriz de permisos
    return false;
}

bool Servidor::rutaProtegida(const std::string &ruta) {
    return ruta == "/api/perfil" || ruta == "/api/menus" ||
           ruta == "/api/eliminarUsuario" || ruta == "/api/calificaciones" ||
           ruta == "/api/alumnos" || ruta.rfind("/api/alumnos/", 0) == 0 ||
           ruta == "/api/usuarios" || ruta.rfind("/api/usuarios/", 0) == 0;
}

void Servidor::manejarAPI(int cliente, const PeticionHTTP &peticion) {
    const std::string &ruta = peticion.obtenerRuta();
    const std::string &metodo = peticion.obtenerMetodo();
    Sesion sesionActual;

    if (rutaProtegida(ruta)) {
        const std::string sessionId = extraerCookie(peticion, "sessionId");
        if (sessionId.empty() || !validarSesion(sessionId, sesionActual)) {
            enviarErrorJSON(cliente, "401 Unauthorized", "No autenticado");
            return;
        }

        if (!autorizado(ruta, metodo, sesionActual.rol)) {
            std::cout << "[403] " << sanitizarParaLog(sesionActual.usuario)
                      << " (" << sanitizarParaLog(sesionActual.rol) << ") intentó acceder a "
                      << metodo << " " << ruta << std::endl;
            enviarErrorJSON(cliente, "403 Forbidden", "Acceso denegado");
            return;
        }
    }

    if (metodo == "GET") {
        if (ruta == "/api/hola") {
            manejarHola(cliente, peticion);
        } else if (ruta == "/api/version") {
            manejarVersion(cliente, peticion);
        } else if (ruta == "/api/hora") {
            manejarHora(cliente, peticion);
        } else if (ruta == "/api/alumnos") {
            manejarAlumnosGET(cliente, peticion);
        } else if (ruta.rfind("/api/alumnos/", 0) == 0) {
            manejarAlumnoGET(cliente, peticion);
        } else if (ruta == "/api/usuarios") {
            manejarUsuariosGET(cliente, peticion);
        } else if (ruta == "/api/menus") {
            manejarMenusGET(cliente, peticion);
        } else if (ruta.rfind("/api/usuarios/", 0) == 0) {
            manejarUsuarioGET(cliente, peticion);
        } else if (ruta == "/api/perfil") {
            manejarPerfil(cliente, sesionActual);
        } else if (ruta == "/api/calificaciones") {
            manejarCalificacionesGET(cliente, peticion, sesionActual);
        } else if (ruta == "/api/status") {
            manejarEstado(cliente, peticion);
        } else {
            enviar(cliente, RespuestaHTTP("404 Not Found", "text/plain; charset=UTF-8", "Endpoint no encontrado"));
        }
    } else if (metodo == "POST") {
        if (ruta == "/api/login") {
            manejarLogin(cliente, peticion);
        } else if (ruta == "/api/logout") {
            manejarLogout(cliente, peticion);
        } else if (ruta == "/api/usuarios") {
            manejarUsuariosPOST(cliente, peticion);
        } else if (ruta == "/api/calificaciones") {
            manejarCalificacionesPOST(cliente, peticion, sesionActual);
        } else {
            manejarAlumnosPOST(cliente, peticion);
        }
    } else if (metodo == "PUT") {
        if (ruta == "/api/usuarios") {
            manejarUsuarioPUT(cliente, peticion);
        } else {
            manejarAlumnoPUT(cliente, peticion);
        }
    } else if (metodo == "DELETE") {
        if (ruta == "/api/eliminarUsuario") {
            manejarEliminarUsuarioBody(cliente, peticion);
        } else if (ruta.rfind("/api/usuarios/", 0) == 0) {
            manejarUsuarioDELETE(cliente, peticion);
        } else {
            manejarAlumnoDELETE(cliente, peticion);
        }
    }
}

void Servidor::manejarHola(int cliente, const PeticionHTTP &) const {
    enviar(cliente, RespuestaHTTP("200 OK", "text/plain; charset=UTF-8", "Hola desde C++"));
}

void Servidor::manejarVersion(int cliente, const PeticionHTTP &) const {
    enviar(cliente, RespuestaHTTP("200 OK", "text/plain; charset=UTF-8", "Servidor v1.0.0"));
}

void Servidor::manejarHora(int cliente, const PeticionHTTP &peticion) const {
    std::time_t ahora = std::time(nullptr);
    if (ahora == static_cast<std::time_t>(-1)) {
        enviar(cliente, RespuestaHTTP("500 Internal Server Error", "text/plain; charset=UTF-8", "Error al obtener la hora"));
        std::cout << "[RESPUESTA] 500 Internal Server Error" << std::endl;
        return;
    }

    std::tm *tmLocal = std::localtime(&ahora);
    if (tmLocal == nullptr) {
        enviar(cliente, RespuestaHTTP("500 Internal Server Error", "text/plain; charset=UTF-8", "Error al obtener la hora"));
        std::cout << "[RESPUESTA] 500 Internal Server Error" << std::endl;
        return;
    }

    char buf[32];
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tmLocal) == 0) {
        enviar(cliente, RespuestaHTTP("500 Internal Server Error", "text/plain; charset=UTF-8", "Error al obtener la hora"));
        std::cout << "[RESPUESTA] 500 Internal Server Error" << std::endl;
        return;
    }

    enviar(cliente, RespuestaHTTP("200 OK", "text/plain; charset=UTF-8", std::string(buf)));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarEstado(int cliente, const PeticionHTTP &) const {
    enviar(cliente, RespuestaHTTP("200 OK", "text/plain; charset=UTF-8", "OK"));
}

void Servidor::manejarAlumnosGET(int cliente, const PeticionHTTP &) {
    std::vector<AlumnoAcademico> lista = baseDatos->listarAlumnos();
    enviar(cliente, RespuestaHTTP::json("200 OK", Utilidades::listaAJSON(lista)));
    std::cout << "[RESPUESTA] 200 OK - /api/alumnos (" << lista.size() << " registros)" << std::endl;
}

void Servidor::manejarAlumnoGET(int cliente, const PeticionHTTP &peticion) {
    std::string matricula;
    std::string errorRuta;

    if (!obtenerClaveRuta(peticion.obtenerRuta(), "/api/alumnos/", matricula, errorRuta)) {
        enviarErrorJSON(cliente, "400 Bad Request", errorRuta);
        return;
    }

    AlumnoAcademico alumno = baseDatos->buscarAlumno(matricula);
    if (alumno.obtenerMatricula().empty()) {
        enviarErrorJSON(cliente, "404 Not Found", "Alumno no encontrado");
        return;
    }

    enviar(cliente, RespuestaHTTP::json("200 OK", alumno.aJSON()));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarAlumnosPOST(int cliente, const PeticionHTTP &peticion) {
    AlumnoAcademico alumno;
    std::string error;

    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
    } else if (!AlumnoAcademico::desdeJSON(peticion.obtenerCuerpo(), alumno, error)) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
    } else if (baseDatos->existeAlumno(alumno.obtenerMatricula())) {
        enviarErrorJSON(cliente, "409 Conflict", "La matrícula " + alumno.obtenerMatricula() + " ya está registrada");
    } else if (!baseDatos->guardarAlumno(alumno)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
    } else {
        std::cout << "[ALUMNO] Guardado nombre=" << alumno.obtenerNombre() << ", edad=" << alumno.obtenerEdad()
                  << ", matricula=" << alumno.obtenerMatricula() << std::endl;
        enviar(cliente, RespuestaHTTP::json("201 Created", alumno.aJSON()));
        std::cout << "[RESPUESTA] 201 Created - " << peticion.obtenerRuta() << std::endl;
    }
}

void Servidor::manejarAlumnoPUT(int cliente, const PeticionHTTP &peticion) {
    std::string matricula;
    std::string errorRuta;

    if (!obtenerClaveRuta(peticion.obtenerRuta(), "/api/alumnos/", matricula, errorRuta)) {
        enviarErrorJSON(cliente, "400 Bad Request", errorRuta);
        return;
    }

    if (!baseDatos->existeAlumno(matricula)) {
        enviarErrorJSON(cliente, "404 Not Found", "Alumno no encontrado");
        return;
    }
    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
        return;
    }

    AlumnoAcademico alumno;
    std::string error;
    if (!AlumnoAcademico::desdeJSON(peticion.obtenerCuerpo(), alumno, error)) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
        return;
    }
    if (alumno.obtenerMatricula() != matricula) {
        enviarErrorJSON(cliente, "400 Bad Request", "La matrícula del cuerpo debe coincidir con la ruta");
        return;
    }
    if (!baseDatos->actualizarAlumno(alumno)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[ALUMNO] Actualizado nombre=" << alumno.obtenerNombre() << ", edad=" << alumno.obtenerEdad()
              << ", matricula=" << alumno.obtenerMatricula() << std::endl;
    enviar(cliente, RespuestaHTTP::json("200 OK", alumno.aJSON()));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarAlumnoDELETE(int cliente, const PeticionHTTP &peticion) {
    std::string matricula;
    std::string errorRuta;

    if (!obtenerClaveRuta(peticion.obtenerRuta(), "/api/alumnos/", matricula, errorRuta)) {
        enviarErrorJSON(cliente, "400 Bad Request", errorRuta);
        return;
    }

    std::cout << "[API] DELETE " << peticion.obtenerRuta() << std::endl;
    if (!baseDatos->existeAlumno(matricula)) {
        enviarErrorJSON(cliente, "404 Not Found", "Alumno no encontrado");
        return;
    }
    if (!baseDatos->eliminarAlumno(matricula)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[ALUMNO] Eliminado matricula=" << matricula << std::endl;
    enviar(cliente, RespuestaHTTP::json("200 OK", "{\"ok\":true}"));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarUsuariosGET(int cliente, const PeticionHTTP &) {
    auto lista = baseDatos->listarUsuarios();
    std::string json = "[";
    for (size_t i = 0; i < lista.size(); ++i) {
        if (i > 0) {
            json += ",";
        }
        json += lista[i]->aJSON();
    }
    json += "]";
    enviar(cliente, RespuestaHTTP::json("200 OK", json));
    std::cout << "[RESPUESTA] 200 OK - /api/usuarios (" << lista.size() << " registros)" << std::endl;
}

void Servidor::manejarUsuarioGET(int cliente, const PeticionHTTP &peticion) {
    std::string clave;
    std::string errorRuta;

    if (!obtenerClaveRuta(peticion.obtenerRuta(), "/api/usuarios/", clave, errorRuta)) {
        enviarErrorJSON(cliente, "400 Bad Request", errorRuta);
        return;
    }

    auto usuario = baseDatos->buscarUsuario(clave);
    if (!usuario) {
        enviarErrorJSON(cliente, "404 Not Found", "Usuario no encontrado");
        return;
    }

    enviar(cliente, RespuestaHTTP::json("200 OK", usuario->aJSON()));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarUsuariosPOST(int cliente, const PeticionHTTP &peticion) {
    std::string error;

    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
        return;
    }

    auto usuario = crearUsuarioDesdeJSON(peticion.obtenerCuerpo(), error);
    if (!usuario) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
    } else if (baseDatos->existeUsuario(usuario->obtenerUsuario())) {
        enviarErrorJSON(cliente, "409 Conflict", "El usuario " + usuario->obtenerUsuario() + " ya está registrado");
    } else if (!baseDatos->guardarUsuario(*usuario)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
    } else {
        std::cout << "[USUARIO] Guardado usuario=" << usuario->obtenerUsuario() << ", rol=" << usuario->obtenerRol() << std::endl;
        enviar(cliente, RespuestaHTTP::json("201 Created", usuario->aJSON()));
        std::cout << "[RESPUESTA] 201 Created - " << peticion.obtenerRuta() << std::endl;
    }
}

void Servidor::manejarUsuarioPUT(int cliente, const PeticionHTTP &peticion) {
    std::string error;

    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
        return;
    }

    auto usuario = crearUsuarioDesdeJSON(peticion.obtenerCuerpo(), error);
    if (!usuario) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
        return;
    }
    if (!baseDatos->existeUsuario(usuario->obtenerUsuario())) {
        enviarErrorJSON(cliente, "404 Not Found", "Usuario no encontrado");
        return;
    }
    if (!baseDatos->actualizarUsuario(*usuario)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[USUARIO] Actualizado usuario=" << usuario->obtenerUsuario() << ", rol=" << usuario->obtenerRol() << std::endl;
    enviar(cliente, RespuestaHTTP::json("200 OK", usuario->aJSON()));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::manejarMenusGET(int cliente, const PeticionHTTP &) {
    auto usuarios = baseDatos->listarUsuarios();
    std::string json = "[";
    for (size_t i = 0; i < usuarios.size(); ++i) {
        if (i > 0) {
            json += ",";
        }
        json += "{\"usuario\":\"" + RespuestaHTTP::escaparJSON(usuarios[i]->obtenerUsuario()) + "\",";
        json += "\"rol\":\"" + RespuestaHTTP::escaparJSON(usuarios[i]->obtenerRol()) + "\",";
        json += "\"menu\":\"" + RespuestaHTTP::escaparJSON(usuarios[i]->obtenerMenu()) + "\"}";
    }
    json += "]";
    enviar(cliente, RespuestaHTTP::json("200 OK", json));
    std::cout << "[RESPUESTA] 200 OK - /api/menus (" << usuarios.size() << " registros)" << std::endl;
}

bool Servidor::parsearCredencialesLogin(const std::string &cuerpo, std::string &usuario, std::string &contrasena) {
    std::map<std::string, Utilidades::CampoJson> campos;
    std::string error;
    if (!Utilidades::analizarObjetoJson(cuerpo, campos, error)) {
        return false;
    }
    if (campos.size() != 2) {
        return false;
    }

    auto campoUsuario = campos.find("usuario");
    auto campoContrasena = campos.find("contrasena");
    if (campoUsuario == campos.end() || campoContrasena == campos.end()) {
        return false;
    }
    if (!campoUsuario->second.esTexto || !campoContrasena->second.esTexto) {
        return false;
    }

    usuario = campoUsuario->second.texto;
    contrasena = campoContrasena->second.texto;
    if (usuario.empty() || contrasena.empty()) {
        return false;
    }
    if (usuario.size() > LONGITUD_USUARIO_MAXIMA || contrasena.size() > LONGITUD_CONTRASENA_MAXIMA) {
        return false;
    }
    for (unsigned char caracter : usuario) {
        if (std::iscntrl(caracter)) {
            return false;
        }
    }
    for (unsigned char caracter : contrasena) {
        if (std::iscntrl(caracter)) {
            return false;
        }
    }
    return true;
}

std::string Servidor::sanitizarParaLog(const std::string &texto) {
    std::string resultado;
    for (unsigned char caracter : texto) {
        if (std::isalnum(caracter) || caracter == '_' || caracter == '-' || caracter == '.' || caracter == '@') {
            resultado.push_back(static_cast<char>(caracter));
        } else {
            resultado.push_back('?');
        }
    }
    return resultado.substr(0, LONGITUD_USUARIO_MAXIMA);
}

std::string Servidor::formatearMomento(std::time_t momento) {
    std::tm *tiempo = std::localtime(&momento);
    if (tiempo == nullptr) {
        return "";
    }
    std::ostringstream flujo;
    flujo << std::put_time(tiempo, "%Y-%m-%d %H:%M:%S");
    return flujo.str();
}

std::string Servidor::generarSessionId() {
    static std::random_device dispositivo;
    static std::mt19937_64 generador(dispositivo());
    static std::uniform_int_distribution<std::uint64_t> distribucion;

    const std::uint64_t primera = distribucion(generador);
    const std::uint64_t segunda = distribucion(generador);

    char bufer[33];
    std::snprintf(bufer, sizeof(bufer), "%016llx%016llx",
                  static_cast<unsigned long long>(primera),
                  static_cast<unsigned long long>(segunda));
    return std::string(bufer);
}

std::string Servidor::crearSesion(const std::string &usuario, const std::string &rol) {
    const std::string id = generarSessionId();
    const std::time_t ahora = std::time(nullptr);

    std::lock_guard<std::mutex> candado(candadoSesiones);
    sesiones[id] = Sesion{usuario, rol, ahora, ahora, ahora + DURACION_SESION};
    return id;
}

bool Servidor::validarSesion(const std::string &id, Sesion &salida) {
    std::lock_guard<std::mutex> candado(candadoSesiones);
    auto sesion = sesiones.find(id);
    if (sesion == sesiones.end()) {
        return false;
    }

    const std::time_t ahora = std::time(nullptr);
    if (ahora > sesion->second.expira || ahora - sesion->second.ultimaActividad > INACTIVIDAD_MAXIMA) {
        sesiones.erase(sesion);
        return false;
    }

    sesion->second.ultimaActividad = ahora;
    salida = sesion->second;
    return true;
}

std::string Servidor::extraerCookie(const PeticionHTTP &peticion, const std::string &nombre) {
    std::string cabeceraCookie;
    if (!peticion.obtenerCabecera("Cookie", cabeceraCookie)) {
        return "";
    }

    std::stringstream flujo(cabeceraCookie);
    std::string pareja;
    while (std::getline(flujo, pareja, ';')) {
        pareja = Utilidades::recortarEspacios(pareja);
        const size_t igual = pareja.find('=');
        if (igual == std::string::npos) {
            continue;
        }
        if (Utilidades::recortarEspacios(pareja.substr(0, igual)) == nombre) {
            return Utilidades::recortarEspacios(pareja.substr(igual + 1));
        }
    }
    return "";
}

bool Servidor::comprobarBloqueoLogin(const std::string &usuario) {
    std::lock_guard<std::mutex> candado(candadoLogin);
    auto bloqueo = bloqueoLoginHasta.find(usuario);
    if (bloqueo == bloqueoLoginHasta.end()) {
        return false;
    }
    if (std::time(nullptr) < bloqueo->second) {
        return true;
    }
    bloqueoLoginHasta.erase(bloqueo);
    return false;
}

bool Servidor::registrarFalloLogin(const std::string &usuario) {
    std::lock_guard<std::mutex> candado(candadoLogin);
    int &intentos = intentosFallidosLogin[usuario];
    ++intentos;
    if (intentos < INTENTOS_LOGIN_PERMITIDOS) {
        return false;
    }
    bloqueoLoginHasta[usuario] = std::time(nullptr) + SEGUNDOS_BLOQUEO_LOGIN;
    intentosFallidosLogin.erase(usuario);
    return true;
}

void Servidor::registrarExitoLogin(const std::string &usuario) {
    std::lock_guard<std::mutex> candado(candadoLogin);
    intentosFallidosLogin.erase(usuario);
    bloqueoLoginHasta.erase(usuario);
}

void Servidor::manejarLogin(int cliente, const PeticionHTTP &peticion) {
    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "Formato no soportado");
        return;
    }

    std::string usuario;
    std::string contrasena;
    if (!parsearCredencialesLogin(peticion.obtenerCuerpo(), usuario, contrasena)) {
        enviarErrorJSON(cliente, "400 Bad Request", "Datos incompletos");
        return;
    }

    const std::string usuarioLog = sanitizarParaLog(usuario);
    const std::time_t momento = std::time(nullptr);
    const std::string marcaTiempo = formatearMomento(momento);

    if (comprobarBloqueoLogin(usuario)) {
        std::cout << "[LOGIN BLOQUEADO] " << usuarioLog << " - " << marcaTiempo << std::endl;
        enviarErrorJSON(cliente, "429 Too Many Requests", "Demasiados intentos fallidos");
        return;
    }

    std::unique_ptr<Usuario> encontrado;
    try {
        encontrado = baseDatos->buscarUsuario(usuario);
    } catch (const std::exception &) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error del servidor");
        return;
    }
    if (!encontrado || encontrado->obtenerContrasena() != contrasena) {
        const bool bloqueado = registrarFalloLogin(usuario);
        std::cout << "[LOGIN FALLIDO] " << usuarioLog << " - " << marcaTiempo << std::endl;
        if (bloqueado) {
            std::cout << "[LOGIN BLOQUEADO] " << usuarioLog << " - " << marcaTiempo << std::endl;
            enviarErrorJSON(cliente, "429 Too Many Requests", "Demasiados intentos fallidos");
        } else {
            enviarErrorJSON(cliente, "401 Unauthorized", "Credenciales inválidas");
        }
        return;
    }

    registrarExitoLogin(usuario);

    const std::string sessionId = crearSesion(encontrado->obtenerUsuario(), encontrado->obtenerRol());
    const std::string cookie = "sessionId=" + sessionId + "; Path=/; HttpOnly; SameSite=Lax; Max-Age="
                             + std::to_string(DURACION_SESION);

    std::string json = "{\"ok\":true,";
    json += "\"mensaje\":\"Bienvenido, " + RespuestaHTTP::escaparJSON(encontrado->obtenerNombre()) + "\",";
    json += "\"usuario\":\"" + RespuestaHTTP::escaparJSON(encontrado->obtenerUsuario()) + "\",";
    json += "\"nombre\":\"" + RespuestaHTTP::escaparJSON(encontrado->obtenerNombre()) + "\",";
    json += "\"rol\":\"" + RespuestaHTTP::escaparJSON(encontrado->obtenerRol()) + "\"}";
    enviar(cliente, respuestaJSONConCookie("200 OK", json, cookie));
    std::cout << "[LOGIN OK] " << usuarioLog << " (" << sanitizarParaLog(encontrado->obtenerRol())
              << ") sesión=" << sessionId.substr(0, 8) << "... - " << marcaTiempo << std::endl;
    std::cout << "[RESPUESTA] 200 OK - /api/login" << std::endl;
}

void Servidor::manejarLogout(int cliente, const PeticionHTTP &peticion) {
    const std::string sessionId = extraerCookie(peticion, "sessionId");
    if (!sessionId.empty()) {
        std::lock_guard<std::mutex> candado(candadoSesiones);
        sesiones.erase(sessionId);
        std::cout << "[LOGOUT] sesión " << sessionId.substr(0, 8) << "..." << std::endl;
    }

    const std::string cookie = "sessionId=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0";
    enviar(cliente, respuestaJSONConCookie("200 OK", "{\"ok\":true}", cookie));
    std::cout << "[RESPUESTA] 200 OK - /api/logout" << std::endl;
}

void Servidor::manejarPerfil(int cliente, const Sesion &sesion) {
    std::string json = "{\"ok\":true,";
    json += "\"usuario\":\"" + RespuestaHTTP::escaparJSON(sesion.usuario) + "\",";
    json += "\"rol\":\"" + RespuestaHTTP::escaparJSON(sesion.rol) + "\",";
    json += "\"ultimaActividad\":" + std::to_string(static_cast<long long>(sesion.ultimaActividad)) + "}";
    enviar(cliente, RespuestaHTTP::json("200 OK", json));
    std::cout << "[RESPUESTA] 200 OK - /api/perfil (" << sanitizarParaLog(sesion.usuario) << ")" << std::endl;
}

std::string Servidor::extraerParametroQuery(const std::string &objetivo, const std::string &clave) {
    size_t posQ = objetivo.find('?');
    if (posQ == std::string::npos) {
        return "";
    }

    std::stringstream flujo(objetivo.substr(posQ + 1));
    std::string par;
    while (std::getline(flujo, par, '&')) {
        size_t eq = par.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string k;
        std::string v;
        if (Utilidades::decodificarURL(par.substr(0, eq), k) && k == clave) {
            if (Utilidades::decodificarURL(par.substr(eq + 1), v)) {
                return v;
            }
            return par.substr(eq + 1);
        }
    }
    return "";
}

void Servidor::manejarEliminarUsuarioBody(int cliente, const PeticionHTTP &peticion) {
    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
        return;
    }

    std::map<std::string, Utilidades::CampoJson> campos;
    std::string error;
    if (!Utilidades::analizarObjetoJson(peticion.obtenerCuerpo(), campos, error)) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
        return;
    }

    auto itUsuario = campos.find("usuario");
    if (itUsuario == campos.end() || !itUsuario->second.esTexto ||
        Utilidades::recortarEspacios(itUsuario->second.texto).empty()) {
        enviarErrorJSON(cliente, "400 Bad Request", "Falta el usuario");
        return;
    }

    const std::string usuario = Utilidades::recortarEspacios(itUsuario->second.texto);
    if (!baseDatos->existeUsuario(usuario)) {
        enviarErrorJSON(cliente, "404 Not Found", "Usuario no encontrado");
        return;
    }
    if (!baseDatos->eliminarUsuario(usuario)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[USUARIO] Eliminado vía /api/eliminarUsuario usuario=" << sanitizarParaLog(usuario) << std::endl;
    enviar(cliente, RespuestaHTTP::json("200 OK", "{\"ok\":true}"));
    std::cout << "[RESPUESTA] 200 OK - /api/eliminarUsuario" << std::endl;
}

void Servidor::manejarCalificacionesGET(int cliente, const PeticionHTTP &peticion, const Sesion &sesion) {
    const std::string alumnoSolicitado = extraerParametroQuery(peticion.obtenerObjetivo(), "alumno");
    std::string filtro = alumnoSolicitado;

    // Autorización por recurso (mini-reto): un alumno solo puede ver sus propias calificaciones
    if (sesion.rol == "alumno") {
        if (!alumnoSolicitado.empty() && alumnoSolicitado != sesion.usuario) {
            std::cout << "[403] " << sanitizarParaLog(sesion.usuario)
                      << " (alumno) intentó consultar calificaciones de "
                      << sanitizarParaLog(alumnoSolicitado) << std::endl;
            enviarErrorJSON(cliente, "403 Forbidden", "Acceso denegado");
            return;
        }
        filtro = sesion.usuario;
    }

    std::vector<Calificacion> lista = baseDatos->listarCalificaciones(filtro);
    enviar(cliente, RespuestaHTTP::json("200 OK", Utilidades::listaAJSON(lista)));
    std::cout << "[RESPUESTA] 200 OK - /api/calificaciones (" << lista.size() << " registros)" << std::endl;
}

void Servidor::manejarCalificacionesPOST(int cliente, const PeticionHTTP &peticion, const Sesion &sesion) {
    if (!peticion.esContentTypeJSON()) {
        enviarErrorJSON(cliente, "415 Unsupported Media Type", "El Content-Type debe ser application/json");
        return;
    }

    Calificacion calificacion;
    std::string error;
    if (!Calificacion::desdeJSON(peticion.obtenerCuerpo(), sesion.usuario, calificacion, error)) {
        enviarErrorJSON(cliente, "400 Bad Request", error);
        return;
    }

    if (!baseDatos->guardarCalificacion(calificacion)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[CALIFICACION] Guardada alumno=" << sanitizarParaLog(calificacion.obtenerAlumno())
              << ", materia=" << sanitizarParaLog(calificacion.obtenerMateria()) << std::endl;
    enviar(cliente, RespuestaHTTP::json("201 Created", calificacion.aJSON()));
    std::cout << "[RESPUESTA] 201 Created - /api/calificaciones" << std::endl;
}

void Servidor::manejarUsuarioDELETE(int cliente, const PeticionHTTP &peticion) {
    std::string clave;
    std::string errorRuta;

    if (!obtenerClaveRuta(peticion.obtenerRuta(), "/api/usuarios/", clave, errorRuta)) {
        enviarErrorJSON(cliente, "400 Bad Request", errorRuta);
        return;
    }

    std::cout << "[API] DELETE " << peticion.obtenerRuta() << std::endl;
    if (!baseDatos->existeUsuario(clave)) {
        enviarErrorJSON(cliente, "404 Not Found", "Usuario no encontrado");
        return;
    }
    if (!baseDatos->eliminarUsuario(clave)) {
        enviarErrorJSON(cliente, "500 Internal Server Error", "Error de base de datos");
        return;
    }

    std::cout << "[USUARIO] Eliminado usuario=" << clave << std::endl;
    enviar(cliente, RespuestaHTTP::json("200 OK", "{\"ok\":true}"));
    std::cout << "[RESPUESTA] 200 OK - " << peticion.obtenerRuta() << std::endl;
}

void Servidor::servirArchivo(int cliente, const PeticionHTTP &peticion) const {
    std::string rutaDecodificada;
    if (!Utilidades::decodificarURL(peticion.obtenerRuta(), rutaDecodificada)) {
        enviarErrorHTML(cliente, "400 Bad Request", "400 - Ruta inválida", "La ruta solicitada no tiene una codificación válida.");
        return;
    }

    if (rutaDecodificada.empty()) {
        rutaDecodificada = "/";
    }

    if (rutaDecodificada.front() != '/') {
        enviarErrorHTML(cliente, "400 Bad Request", "400 - Ruta inválida", "La ruta solicitada debe comenzar con /.");
        return;
    }

    if (rutaDecodificada == "/") {
        rutaDecodificada = "/index.html";
    }

    std::string rutaRelativa = rutaDecodificada.substr(1);
    fs::path archivoResuelto;
    if (!resolverRutaPublica(rutaRelativa, archivoResuelto)) {
        enviarErrorHTML(cliente, "404 Not Found", "404 - Archivo no encontrado", "El archivo solicitado no existe o la ruta no está permitida.");
        return;
    }

    std::string contenido;
    if (!leerArchivo(archivoResuelto.string(), contenido)) {
        enviarErrorHTML(cliente, "404 Not Found", "404 - Archivo no encontrado", "No se pudo leer el archivo solicitado.");
        return;
    }

    std::string extension = obtenerExtension(rutaDecodificada);
    std::string tipoMIME = obtenerMIME(extension);
    enviar(cliente, RespuestaHTTP("200 OK", tipoMIME, contenido));
    std::cout << "[RESPUESTA] 200 OK - " << archivoResuelto.string() << " (" << contenido.size() << " bytes)" << std::endl;
}

bool Servidor::leerArchivo(const std::string &ruta, std::string &contenido) {
    std::ifstream archivo(ruta, std::ios::binary);
    if (!archivo.is_open()) {
        return false;
    }

    archivo.seekg(0, std::ios::end);
    std::streamoff tamano = archivo.tellg();
    if (tamano < 0) {
        return false;
    }

    archivo.seekg(0, std::ios::beg);
    if (!archivo) {
        return false;
    }

    contenido.resize(static_cast<size_t>(tamano));
    if (tamano > 0) {
        archivo.read(contenido.data(), static_cast<std::streamsize>(tamano));
        if (!archivo) {
            return false;
        }
    }

    return true;
}

std::string Servidor::obtenerExtension(const std::string &ruta) {
    size_t punto = ruta.find_last_of('.');
    size_t barra = ruta.find_last_of('/');
    if (punto == std::string::npos || (barra != std::string::npos && punto < barra)) {
        return "";
    }

    std::string extension = ruta.substr(punto + 1);
    for (char &caracter : extension) {
        caracter = static_cast<char>(std::tolower(static_cast<unsigned char>(caracter)));
    }
    return extension;
}

std::string Servidor::obtenerMIME(const std::string &extension) {
    if (extension == "html" || extension == "htm") return "text/html; charset=UTF-8";
    if (extension == "css") return "text/css; charset=UTF-8";
    if (extension == "js" || extension == "mjs") return "application/javascript; charset=UTF-8";
    if (extension == "json") return "application/json; charset=UTF-8";
    if (extension == "txt") return "text/plain; charset=UTF-8";
    if (extension == "xml") return "application/xml; charset=UTF-8";
    if (extension == "svg") return "image/svg+xml";
    if (extension == "png") return "image/png";
    if (extension == "jpg" || extension == "jpeg") return "image/jpeg";
    if (extension == "gif") return "image/gif";
    if (extension == "webp") return "image/webp";
    if (extension == "avif") return "image/avif";
    if (extension == "ico") return "image/x-icon";
    if (extension == "woff") return "font/woff";
    if (extension == "woff2") return "font/woff2";
    if (extension == "ttf") return "font/ttf";
    if (extension == "otf") return "font/otf";
    if (extension == "pdf") return "application/pdf";
    if (extension == "mp4") return "video/mp4";
    if (extension == "webm") return "video/webm";
    if (extension == "wasm") return "application/wasm";
    return "application/octet-stream";
}

bool Servidor::resolverRutaPublica(const std::string &rutaRelativa, fs::path &rutaResuelta) const {
    std::error_code error;
    fs::path candidata = raizPublica / fs::path(rutaRelativa);
    fs::path canonica = fs::canonical(candidata, error);
    if (error) {
        return false;
    }

    auto componenteRaiz = raizPublica.begin();
    auto componenteCanonica = canonica.begin();
    for (; componenteRaiz != raizPublica.end(); ++componenteRaiz, ++componenteCanonica) {
        if (componenteCanonica == canonica.end() || *componenteRaiz != *componenteCanonica) {
            return false;
        }
    }

    if (!fs::is_regular_file(canonica, error) || error) {
        return false;
    }

    rutaResuelta = canonica;
    return true;
}

bool Servidor::obtenerClaveRuta(const std::string &ruta, const std::string &prefijo, std::string &clave, std::string &error) {
    if (ruta.rfind(prefijo, 0) != 0) {
        error = "La ruta debe ser " + prefijo + "{clave}";
        return false;
    }

    if (!Utilidades::decodificarURL(ruta.substr(prefijo.size()), clave)) {
        error = "La clave de la ruta no tiene una codificación válida";
        return false;
    }

    if (clave.empty()) {
        error = "No se indicó la clave";
        return false;
    }

    return true;
}

void Servidor::ejecutar() {
    if (!activo.load() || !baseDatos->conectar()) {
        std::cerr << "No se pudo conectar a la base de datos" << std::endl;
        return;
    }

    if (!crearSocket()) {
        return;
    }

    imprimirInicio();

    while (activo.load()) {
        sockaddr_in direccionCliente{};
        socklen_t tamanoDireccionCliente = sizeof(direccionCliente);
        int clienteSocket = accept(socketServidor, (struct sockaddr *)&direccionCliente, &tamanoDireccionCliente);
        if (!aceptarCliente(clienteSocket, direccionCliente)) {
            if (!activo.load()) {
                break;
            }
            continue;
        }

        try {
            atenderCliente(clienteSocket);
        } catch (const std::exception &error) {
            std::cerr << "[ERROR] " << error.what() << std::endl;
        }

        close(clienteSocket);
        std::cout << "[CONEXIÓN] Cerrada" << std::endl;
    }
}

bool ejecutarPruebasMemoria() {
    std::unique_ptr<IBaseDatos> bd = std::make_unique<BaseDatosEnMemoria>();
    bool correcto = true;

    auto comprobar = [&correcto](bool condicion, const char *mensaje) {
        if (!condicion) {
            std::cerr << "[PRUEBA] Fallo: " << mensaje << std::endl;
            correcto = false;
        }
    };

    comprobar(bd->conectar(), "conectar");
    comprobar(bd->guardarUsuario(*crearUsuario("Ana López", "ana_lopez", "1234", "alumno", {{"matricula", "A001"}, {"carrera", "TI"}, {"semestre", "3"}})), "guardar usuario");
    comprobar(!bd->guardarUsuario(*crearUsuario("Ana López", "ana_lopez", "1234", "alumno")), "usuario duplicado");
    comprobar(bd->existeUsuario("ana_lopez"), "existe usuario");
    auto buscado = bd->buscarUsuario("ana_lopez");
    comprobar(buscado && buscado->obtenerNombre() == "Ana López", "buscar usuario");
    comprobar(buscado && buscado->obtenerMenu().find("Menú Alumno") != std::string::npos, "menu alumno");
    comprobar(bd->listarUsuarios().size() == 1, "listar usuarios");
    comprobar(bd->actualizarUsuario(*crearUsuario("Ana López", "ana_lopez", "5678", "maestro", {{"especialidad", "Matemáticas"}, {"numeroEmpleado", "M001"}})), "actualizar usuario");
    auto actualizado = bd->buscarUsuario("ana_lopez");
    comprobar(actualizado && actualizado->obtenerRol() == "maestro", "rol actualizado");
    comprobar(actualizado && actualizado->obtenerMenu().find("Menú Maestro") != std::string::npos, "menu maestro");
    comprobar(bd->eliminarUsuario("ana_lopez"), "eliminar usuario");
    comprobar(!bd->eliminarUsuario("ana_lopez"), "eliminar usuario inexistente");
    comprobar(bd->listarUsuarios().empty(), "listar usuarios vacío");

    comprobar(bd->guardarUsuario(*crearUsuario("Carlos Admin", "carlos_admin", "1234", "admin", {{"departamento", "Sistemas"}, {"nivelAcceso", "alto"}})), "guardar admin");
    comprobar(bd->guardarUsuario(*crearUsuario("Bea Biblio", "bea_biblio", "1234", "bibliotecario", {{"codigo", "B001"}, {"area", "Central"}})), "guardar bibliotecario");
    auto lista = bd->listarUsuarios();
    comprobar(lista.size() == 2, "listar polimórfico");
    bool vioAdmin = false;
    bool vioBiblio = false;
    for (const auto &u : lista) {
        if (u->obtenerMenu().find("Menú Administrador") != std::string::npos) vioAdmin = true;
        if (u->obtenerMenu().find("Menú Bibliotecario") != std::string::npos) vioBiblio = true;
    }
    comprobar(vioAdmin && vioBiblio, "menus polimórficos");

    comprobar(bd->guardarAlumno(AlumnoAcademico("Ana", 20, "A001")), "guardar alumno");
    comprobar(!bd->guardarAlumno(AlumnoAcademico("Ana", 20, "A001")), "alumno duplicado");
    comprobar(bd->existeAlumno("A001"), "existe alumno");
    comprobar(bd->buscarAlumno("A001").obtenerEdad() == 20, "buscar alumno");
    comprobar(bd->listarAlumnos().size() == 1, "listar alumnos");
    comprobar(bd->actualizarAlumno(AlumnoAcademico("Ana López", 21, "A001")), "actualizar alumno");
    comprobar(bd->buscarAlumno("A001").obtenerEdad() == 21, "edad actualizada");
    comprobar(bd->eliminarAlumno("A001"), "eliminar alumno");
    comprobar(!bd->eliminarAlumno("A001"), "eliminar alumno inexistente");
    comprobar(bd->listarAlumnos().empty(), "listar alumnos vacío");

    bd->desconectar();

    if (correcto) {
        std::cout << "[PRUEBA] BaseDatosEnMemoria a través de IBaseDatos: OK" << std::endl;
    }
    return correcto;
}

int main(int argc, char **argv) {
    std::signal(SIGPIPE, SIG_IGN);

    try {
        if (argc > 1 && std::string(argv[1]) == "--prueba-memoria") {
            return ejecutarPruebasMemoria() ? 0 : 1;
        }

        if (argc > 1 && std::string(argv[1]) == "--dos-instancias") {
            fs::path temporal = fs::temp_directory_path();
            std::string rutaUno = (temporal / "sistema-escolar-demo-8080.db").string();
            std::string rutaDos = (temporal / "sistema-escolar-demo-8081.db").string();
            Servidor primero(PUERTO_DEMO, RUTA_PUBLICA, std::make_unique<BaseDatosSQL>(rutaUno), rutaUno);
            Servidor segundo(PUERTO, RUTA_PUBLICA, std::make_unique<BaseDatosSQL>(rutaDos), rutaDos);
            std::thread hiloPrimero([&primero]() { primero.ejecutar(); });
            std::thread hiloSegundo([&segundo]() { segundo.ejecutar(); });
            hiloPrimero.join();
            hiloSegundo.join();
        } else {
            Servidor servidor(PUERTO, RUTA_PUBLICA, std::make_unique<BaseDatosSQL>(RUTA_DATOS), RUTA_DATOS);
            servidor.ejecutar();
        }
    } catch (const std::exception &error) {
        std::cerr << "Error: " << error.what() << std::endl;
        return 1;
    }

    return 0;
}
