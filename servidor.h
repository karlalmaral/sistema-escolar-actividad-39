#ifndef SERVIDOR_H
#define SERVIDOR_H

#include <atomic>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <netinet/in.h>
#include <set>
#include <string>
#include <unordered_map>

#include "base_datos.h"

struct Sesion {
    std::string usuario;
    std::string rol;
    std::time_t creada;
    std::time_t ultimaActividad;
    std::time_t expira;
};

class PeticionHTTP {
private:
    std::string metodo;
    std::string linea;
    std::string objetivo;
    std::string ruta;
    std::string cabeceras;
    std::string cuerpo;
    size_t finCabeceras;
    size_t inicioCuerpo;
    size_t longitudCuerpo;
    bool tieneLongitud;
    bool longitudValida;

    static std::string extraerMetodo(const std::string &linea);
    static std::string extraerRuta(const std::string &linea);
    static std::string normalizarRuta(std::string objetivo);

public:
    PeticionHTTP();

    bool parsear(const std::string &crudo);
    void establecerCuerpo(const std::string &cuerpo);

    const std::string &obtenerMetodo() const;
    const std::string &obtenerLinea() const;
    const std::string &obtenerObjetivo() const;
    const std::string &obtenerRuta() const;
    const std::string &obtenerCuerpo() const;
    size_t obtenerInicioCuerpo() const;
    size_t obtenerLongitudCuerpo() const;
    bool tieneLongitudCuerpo() const;
    bool longitudCuerpoValida() const;

    bool obtenerCabecera(const std::string &nombre, std::string &valor) const;
    bool esContentTypeJSON() const;
};

class RespuestaHTTP {
private:
    std::string estado;
    std::string tipoMIME;
    std::string contenido;
    std::string cabecerasExtra;

public:
    RespuestaHTTP(std::string estado, std::string tipoMIME, std::string contenido, std::string cabecerasExtra = "");

    std::string serializar() const;
    static RespuestaHTTP json(const std::string &estado, const std::string &contenido);
    static RespuestaHTTP errorJSON(const std::string &estado, const std::string &mensaje);
    static RespuestaHTTP errorHTML(const std::string &estado, const std::string &titulo, const std::string &mensaje);
    static std::string escaparJSON(const std::string &texto);
};

class Servidor {
private:
    int puerto;
    int socketServidor;
    std::string carpetaPublica;
    std::string nombreBaseDatos;
    std::filesystem::path raizPublica;
    std::unique_ptr<IBaseDatos> baseDatos;
    std::atomic<bool> activo{true};
    std::map<std::string, int> intentosFallidosLogin;
    std::map<std::string, std::time_t> bloqueoLoginHasta;
    std::mutex candadoLogin;
    std::unordered_map<std::string, Sesion> sesiones;
    std::mutex candadoSesiones;
    std::map<std::pair<std::string, std::string>, std::set<std::string>> permisos;
    static constexpr int DURACION_SESION = 3600;
    static constexpr int INACTIVIDAD_MAXIMA = 1800;

    void preparar();
    void cargarPermisos();
    bool autorizado(const std::string &ruta, const std::string &metodo, const std::string &rol) const;
    bool crearSocket();
    void imprimirInicio() const;

    static bool aceptarCliente(int clienteSocket, const sockaddr_in &direccionCliente);
    void atenderCliente(int clienteSocket);
    bool leerPeticionCompleta(int cliente, std::string &peticion, size_t &finCabeceras) const;
    bool validarPeticion(int cliente, PeticionHTTP &peticion, std::string &peticionCruda) const;
    bool leerCuerpo(int cliente, std::string &peticion, size_t inicioCuerpo, size_t longitudCuerpo) const;
    static void enviarTodo(int cliente, const char *datos, size_t longitud);
    void enviar(int cliente, const RespuestaHTTP &respuesta) const;
    void enviarErrorHTML(int cliente, const std::string &estado, const std::string &titulo, const std::string &mensaje) const;
    void enviarErrorJSON(int cliente, const std::string &estado, const std::string &mensaje) const;
    void responderMetodoNoPermitido(int cliente) const;
    static RespuestaHTTP respuestaJSONConCookie(const std::string &estado, const std::string &contenido,
                                                const std::string &setCookie);

    void enrutar(int cliente, const PeticionHTTP &peticion);
    void procesarGET(int cliente, const PeticionHTTP &peticion);
    void procesarPOST(int cliente, const PeticionHTTP &peticion);
    void procesarPUT(int cliente, const PeticionHTTP &peticion);
    void procesarDELETE(int cliente, const PeticionHTTP &peticion);
    void manejarAPI(int cliente, const PeticionHTTP &peticion);
    void manejarHola(int cliente, const PeticionHTTP &peticion) const;
    void manejarVersion(int cliente, const PeticionHTTP &peticion) const;
    void manejarHora(int cliente, const PeticionHTTP &peticion) const;
    void manejarEstado(int cliente, const PeticionHTTP &peticion) const;
    void manejarAlumnosGET(int cliente, const PeticionHTTP &peticion);
    void manejarAlumnoGET(int cliente, const PeticionHTTP &peticion);
    void manejarAlumnosPOST(int cliente, const PeticionHTTP &peticion);
    void manejarAlumnoPUT(int cliente, const PeticionHTTP &peticion);
    void manejarAlumnoDELETE(int cliente, const PeticionHTTP &peticion);
    void manejarUsuariosGET(int cliente, const PeticionHTTP &peticion);
    void manejarUsuarioGET(int cliente, const PeticionHTTP &peticion);
    void manejarUsuariosPOST(int cliente, const PeticionHTTP &peticion);
    void manejarUsuarioPUT(int cliente, const PeticionHTTP &peticion);
    void manejarUsuarioDELETE(int cliente, const PeticionHTTP &peticion);
    void manejarMenusGET(int cliente, const PeticionHTTP &peticion);
    void manejarLogin(int cliente, const PeticionHTTP &peticion);
    void manejarLogout(int cliente, const PeticionHTTP &peticion);
    void manejarPerfil(int cliente, const Sesion &sesion);
    void manejarEliminarUsuarioBody(int cliente, const PeticionHTTP &peticion);
    void manejarCalificacionesGET(int cliente, const PeticionHTTP &peticion, const Sesion &sesion);
    void manejarCalificacionesPOST(int cliente, const PeticionHTTP &peticion, const Sesion &sesion);

    static std::string generarSessionId();
    std::string crearSesion(const std::string &usuario, const std::string &rol);
    bool validarSesion(const std::string &id, Sesion &salida);
    static std::string extraerCookie(const PeticionHTTP &peticion, const std::string &nombre);
    static std::string extraerParametroQuery(const std::string &objetivo, const std::string &clave);
    static bool rutaProtegida(const std::string &ruta);

    static bool parsearCredencialesLogin(const std::string &cuerpo, std::string &usuario, std::string &contrasena);
    bool comprobarBloqueoLogin(const std::string &usuario);
    bool registrarFalloLogin(const std::string &usuario);
    void registrarExitoLogin(const std::string &usuario);
    static std::string sanitizarParaLog(const std::string &texto);
    static std::string formatearMomento(std::time_t momento);

    void servirArchivo(int cliente, const PeticionHTTP &peticion) const;

    static bool leerArchivo(const std::string &ruta, std::string &contenido);
    static std::string obtenerExtension(const std::string &ruta);
    static std::string obtenerMIME(const std::string &extension);
    bool resolverRutaPublica(const std::string &rutaRelativa, std::filesystem::path &rutaResuelta) const;
    static bool obtenerClaveRuta(const std::string &ruta, const std::string &prefijo, std::string &clave, std::string &error);

public:
    Servidor(int puerto, const std::string &carpetaPublica, std::unique_ptr<IBaseDatos> baseDatos,
             std::string nombreBaseDatos);
    ~Servidor();

    void ejecutar();
    void detener();
};

#endif
