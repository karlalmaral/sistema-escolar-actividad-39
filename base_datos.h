#ifndef BASE_DATOS_H
#define BASE_DATOS_H

#include <map>
#include <memory>
#include <sqlite3.h>
#include <string>
#include <vector>

#include "modelos.h"

class IBaseDatos {
public:
    virtual ~IBaseDatos() = default;

    virtual bool conectar() = 0;
    virtual void desconectar() = 0;

    virtual bool guardarUsuario(const Usuario &usuario) = 0;
    virtual bool actualizarUsuario(const Usuario &usuario) = 0;
    virtual bool eliminarUsuario(const std::string &usuario) = 0;
    virtual std::unique_ptr<Usuario> buscarUsuario(const std::string &usuario) = 0;
    virtual std::vector<std::unique_ptr<Usuario>> listarUsuarios() = 0;
    virtual bool existeUsuario(const std::string &usuario) = 0;

    virtual bool guardarAlumno(const AlumnoAcademico &alumno) = 0;
    virtual bool actualizarAlumno(const AlumnoAcademico &alumno) = 0;
    virtual bool eliminarAlumno(const std::string &matricula) = 0;
    virtual AlumnoAcademico buscarAlumno(const std::string &matricula) = 0;
    virtual std::vector<AlumnoAcademico> listarAlumnos() = 0;
    virtual bool existeAlumno(const std::string &matricula) = 0;

    virtual bool guardarCalificacion(const Calificacion &calificacion) = 0;
    virtual std::vector<Calificacion> listarCalificaciones(const std::string &filtroAlumno = "") = 0;
};

class BaseDatosSQL : public IBaseDatos {
private:
    sqlite3 *db;
    std::string rutaArchivo;
    bool conectada;

    BaseDatosSQL(const BaseDatosSQL &) = delete;
    BaseDatosSQL &operator=(const BaseDatosSQL &) = delete;

    bool ejecutarSentencia(const char *sql);
    bool crearTablas();
    static std::string columnaTexto(sqlite3_stmt *sentencia, int indice);
    static bool enlazarTexto(sqlite3_stmt *sentencia, int indice, const std::string &valor);
    static bool enlazarEntero(sqlite3_stmt *sentencia, int indice, int valor);
    std::unique_ptr<Usuario> usuarioDesdeFila(sqlite3_stmt *sentencia) const;

public:
    explicit BaseDatosSQL(const std::string &ruta);
    ~BaseDatosSQL() override;

    bool conectar() override;
    void desconectar() override;

    bool guardarUsuario(const Usuario &usuario) override;
    bool actualizarUsuario(const Usuario &usuario) override;
    bool eliminarUsuario(const std::string &usuario) override;
    std::unique_ptr<Usuario> buscarUsuario(const std::string &usuario) override;
    std::vector<std::unique_ptr<Usuario>> listarUsuarios() override;
    bool existeUsuario(const std::string &usuario) override;

    bool guardarAlumno(const AlumnoAcademico &alumno) override;
    bool actualizarAlumno(const AlumnoAcademico &alumno) override;
    bool eliminarAlumno(const std::string &matricula) override;
    AlumnoAcademico buscarAlumno(const std::string &matricula) override;
    std::vector<AlumnoAcademico> listarAlumnos() override;
    bool existeAlumno(const std::string &matricula) override;

    bool guardarCalificacion(const Calificacion &calificacion) override;
    std::vector<Calificacion> listarCalificaciones(const std::string &filtroAlumno = "") override;
};

class BaseDatosEnMemoria : public IBaseDatos {
private:
    std::map<std::string, std::unique_ptr<Usuario>> usuarios;
    std::map<std::string, AlumnoAcademico> alumnos;
    std::vector<Calificacion> calificaciones;
    int siguienteIdCalificacion = 1;

public:
    BaseDatosEnMemoria() = default;
    ~BaseDatosEnMemoria() override = default;

    bool conectar() override;
    void desconectar() override;

    bool guardarUsuario(const Usuario &usuario) override;
    bool actualizarUsuario(const Usuario &usuario) override;
    bool eliminarUsuario(const std::string &usuario) override;
    std::unique_ptr<Usuario> buscarUsuario(const std::string &usuario) override;
    std::vector<std::unique_ptr<Usuario>> listarUsuarios() override;
    bool existeUsuario(const std::string &usuario) override;

    bool guardarAlumno(const AlumnoAcademico &alumno) override;
    bool actualizarAlumno(const AlumnoAcademico &alumno) override;
    bool eliminarAlumno(const std::string &matricula) override;
    AlumnoAcademico buscarAlumno(const std::string &matricula) override;
    std::vector<AlumnoAcademico> listarAlumnos() override;
    bool existeAlumno(const std::string &matricula) override;

    bool guardarCalificacion(const Calificacion &calificacion) override;
    std::vector<Calificacion> listarCalificaciones(const std::string &filtroAlumno = "") override;
};

#endif
