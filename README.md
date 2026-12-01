# Sistema escolar - Actividad 39: Roles y autorización

## ¿De qué trata este proyecto?

Este proyecto continúa el servidor de la **Actividad 38**, escrito en **C++17** con **sockets TCP** y **SQLite**, incorporando **autorización basada en roles (RBAC)** mediante una matriz centralizada de permisos en `Servidor` y validación por recurso.

## Roles y matriz de permisos

| Método | Ruta | Roles permitidos | Notas |
|--------|------|------------------|-------|
| `POST` | `/api/login` | Público | Inicia sesión y crea cookie `sessionId` (`HttpOnly`) |
| `POST` | `/api/logout` | Público | Cierra la sesión y borra la cookie |
| `GET` | `/api/perfil` | `admin`, `maestro`, `alumno`, `bibliotecario` | Devuelve usuario y rol de la sesión |
| `GET` | `/api/menus` | `admin`, `maestro`, `alumno`, `bibliotecario` | Menús polimórficos |
| `DELETE` | `/api/eliminarUsuario` | `admin` | Elimina usuario por cuerpo JSON `{"usuario":"..."}` |
| `GET`/`POST`/`PUT` | `/api/usuarios` | `admin` | Gestión de usuarios |
| `GET`/`PUT`/`DELETE` | `/api/usuarios/{usuario}` | `admin` | Operación sobre un usuario |
| `GET` | `/api/calificaciones` | `admin`, `maestro`, `alumno` | Un alumno solo puede consultar sus propias calificaciones (`?alumno=`) |
| `POST` | `/api/calificaciones` | `admin`, `maestro` | Registra calificaciones en SQLite |
| `GET`/`POST` | `/api/alumnos` | `admin`, `maestro` | Lista y registra alumnos |
| `GET`/`PUT` | `/api/alumnos/{matricula}` | `admin`, `maestro` | Consulta y actualiza alumno |
| `DELETE` | `/api/alumnos/{matricula}` | `admin` | Elimina alumno |

Las rutas no registradas en la matriz son denegadas por defecto (`403 Forbidden`) tras validar la sesión (`401 Unauthorized` si no hay sesión válida).

## Compilación y ejecución

```bash
g++ -std=c++17 -Wall -Wextra -pedantic -o servidor servidor.cpp -lsqlite3
./servidor
```

Pruebas en memoria:

```bash
./servidor --prueba-memoria
```
