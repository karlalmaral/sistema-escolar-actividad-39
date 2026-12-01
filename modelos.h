#ifndef MODELOS_H
#define MODELOS_H

#include <map>
#include <memory>
#include <string>

using CamposEspecificos = std::map<std::string, std::string>;

class Usuario {
protected:
    std::string nombre;
    std::string usuario;
    std::string contrasena;
    std::string rol;

public:
    Usuario(std::string nombre, std::string usuario, std::string contrasena, std::string rol);
    virtual ~Usuario();

    const std::string &obtenerNombre() const;
    const std::string &obtenerUsuario() const;
    const std::string &obtenerContrasena() const;
    const std::string &obtenerRol() const;

    void establecerNombre(const std::string &nombre);
    void establecerUsuario(const std::string &usuario);
    void establecerContrasena(const std::string &contrasena);
    void establecerRol(const std::string &rol);

    bool esValido() const;
    std::string aJSON() const;

    virtual std::string obtenerMenu() const = 0;
    virtual std::unique_ptr<Usuario> clonar() const = 0;
    virtual CamposEspecificos obtenerCamposEspecificos() const = 0;
    virtual void establecerCamposEspecificos(const CamposEspecificos &campos) = 0;

    static bool esRolValido(const std::string &rol);
};

class Alumno : public Usuario {
private:
    std::string matricula;
    std::string carrera;
    std::string semestre;

public:
    Alumno(std::string nombre, std::string usuario, std::string contrasena,
           std::string matricula = "", std::string carrera = "", std::string semestre = "");

    const std::string &obtenerMatricula() const;
    const std::string &obtenerCarrera() const;
    const std::string &obtenerSemestre() const;

    void establecerMatricula(const std::string &matricula);
    void establecerCarrera(const std::string &carrera);
    void establecerSemestre(const std::string &semestre);

    std::string obtenerMenu() const override;
    std::unique_ptr<Usuario> clonar() const override;
    CamposEspecificos obtenerCamposEspecificos() const override;
    void establecerCamposEspecificos(const CamposEspecificos &campos) override;
};

class Maestro : public Usuario {
private:
    std::string especialidad;
    std::string numeroEmpleado;

public:
    Maestro(std::string nombre, std::string usuario, std::string contrasena,
            std::string especialidad = "", std::string numeroEmpleado = "");

    const std::string &obtenerEspecialidad() const;
    const std::string &obtenerNumeroEmpleado() const;

    void establecerEspecialidad(const std::string &especialidad);
    void establecerNumeroEmpleado(const std::string &numeroEmpleado);

    std::string obtenerMenu() const override;
    std::unique_ptr<Usuario> clonar() const override;
    CamposEspecificos obtenerCamposEspecificos() const override;
    void establecerCamposEspecificos(const CamposEspecificos &campos) override;
};

class Administrador : public Usuario {
private:
    std::string departamento;
    std::string nivelAcceso;

public:
    Administrador(std::string nombre, std::string usuario, std::string contrasena,
                  std::string departamento = "", std::string nivelAcceso = "");

    const std::string &obtenerDepartamento() const;
    const std::string &obtenerNivelAcceso() const;

    void establecerDepartamento(const std::string &departamento);
    void establecerNivelAcceso(const std::string &nivelAcceso);

    std::string obtenerMenu() const override;
    std::unique_ptr<Usuario> clonar() const override;
    CamposEspecificos obtenerCamposEspecificos() const override;
    void establecerCamposEspecificos(const CamposEspecificos &campos) override;
};

class Bibliotecario : public Usuario {
private:
    std::string codigo;
    std::string area;

public:
    Bibliotecario(std::string nombre, std::string usuario, std::string contrasena,
                  std::string codigo = "", std::string area = "");

    const std::string &obtenerCodigo() const;
    const std::string &obtenerArea() const;

    void establecerCodigo(const std::string &codigo);
    void establecerArea(const std::string &area);

    std::string obtenerMenu() const override;
    std::unique_ptr<Usuario> clonar() const override;
    CamposEspecificos obtenerCamposEspecificos() const override;
    void establecerCamposEspecificos(const CamposEspecificos &campos) override;
};

std::unique_ptr<Usuario> crearUsuario(const std::string &nombre, const std::string &usuario,
                                      const std::string &contrasena, const std::string &rol,
                                      const CamposEspecificos &campos = {});

std::unique_ptr<Usuario> crearUsuarioDesdeJSON(const std::string &cuerpo, std::string &error);

class AlumnoAcademico {
private:
    std::string nombre;
    int edad;
    std::string matricula;

    static bool validarCampos(const std::string &nombre, const std::string &edadTexto, const std::string &matricula,
                              AlumnoAcademico &alumno, std::string &error);

public:
    AlumnoAcademico();
    AlumnoAcademico(std::string nombre, int edad, std::string matricula);

    const std::string &obtenerNombre() const;
    int obtenerEdad() const;
    const std::string &obtenerMatricula() const;
    void establecerNombre(const std::string &nombre);
    void establecerEdad(int edad);
    void establecerMatricula(const std::string &matricula);

    std::string aJSON() const;
    static bool desdeJSON(const std::string &cuerpo, AlumnoAcademico &alumno, std::string &error);
};

class Calificacion {
private:
    int id;
    std::string alumno;
    std::string materia;
    double calificacion;
    std::string maestro;

public:
    Calificacion();
    Calificacion(int id, std::string alumno, std::string materia, double calificacion, std::string maestro);

    int obtenerId() const;
    const std::string &obtenerAlumno() const;
    const std::string &obtenerMateria() const;
    double obtenerCalificacion() const;
    const std::string &obtenerMaestro() const;

    void establecerId(int id);
    void establecerAlumno(const std::string &alumno);
    void establecerMateria(const std::string &materia);
    void establecerCalificacion(double calificacion);
    void establecerMaestro(const std::string &maestro);

    std::string aJSON() const;
    static bool desdeJSON(const std::string &cuerpo, const std::string &maestro, Calificacion &salida, std::string &error);
};

#endif
