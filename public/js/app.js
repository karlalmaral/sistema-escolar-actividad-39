const tbody = document.querySelector("#tabla-alumnos tbody");
const tablaEstado = document.querySelector("#tabla-estado");
const btnActualizar = document.querySelector("#btn-actualizar");
const resultado = document.querySelector("#resultado-api");
const formulario = document.querySelector("#formulario-registro");
const resultadoFormulario = document.querySelector("#resultado-formulario");
let ultimaPeticion = 0;
let modoEdicion = false;
let matriculaEditando = null;
let btnCancelar = null;

function redirigirSiNoAutenticado(respuesta) {
    if (respuesta.status === 401 && !window.location.pathname.endsWith("/login.html")) {
        window.location.href = "/login.html";
        return true;
    }
    return false;
}

async function cargarAlumnos() {
    if (!tbody) {
        return;
    }

    if (tablaEstado) {
        tablaEstado.textContent = "Cargando...";
    }
    if (btnActualizar) {
        btnActualizar.disabled = true;
    }

    try {
        const respuesta = await fetch("/api/alumnos");
        if (redirigirSiNoAutenticado(respuesta)) {
            return;
        }
        if (!respuesta.ok) {
            throw new Error("HTTP " + respuesta.status);
        }

        const lista = await respuesta.json();
        renderizarTabla(lista);
        actualizarResumenDesdeServidor(lista);

        if (tablaEstado) {
            tablaEstado.textContent = lista.length + " alumno(s)";
        }
    } catch (error) {
        if (tablaEstado) {
            tablaEstado.textContent = "Error al cargar: " + error.message;
        }
        console.error(error);
    } finally {
        if (btnActualizar) {
            btnActualizar.disabled = false;
        }
    }
}

function renderizarTabla(lista) {
    if (!tbody) {
        return;
    }

    tbody.replaceChildren();

    if (!lista || lista.length === 0) {
        const fila = document.createElement("tr");
        const celda = document.createElement("td");
        celda.colSpan = 4;
        celda.className = "vacio";
        celda.textContent = "Sin alumnos registrados";
        fila.appendChild(celda);
        tbody.appendChild(fila);
        return;
    }

    lista.forEach((alumno) => {
        const fila = document.createElement("tr");
        fila.dataset.matricula = alumno.matricula;

        const celdaMatricula = document.createElement("td");
        celdaMatricula.textContent = alumno.matricula;

        const celdaNombre = document.createElement("td");
        celdaNombre.textContent = alumno.nombre;

        const celdaEdad = document.createElement("td");
        celdaEdad.textContent = alumno.edad;

        const celdaAcciones = document.createElement("td");
        celdaAcciones.className = "acciones";

        const botonEditar = document.createElement("button");
        botonEditar.type = "button";
        botonEditar.textContent = "Editar";
        botonEditar.dataset.accion = "editar";
        botonEditar.dataset.matricula = alumno.matricula;

        const botonEliminar = document.createElement("button");
        botonEliminar.type = "button";
        botonEliminar.textContent = "Eliminar";
        botonEliminar.dataset.accion = "eliminar";
        botonEliminar.dataset.matricula = alumno.matricula;

        celdaAcciones.appendChild(botonEditar);
        celdaAcciones.appendChild(botonEliminar);

        fila.appendChild(celdaMatricula);
        fila.appendChild(celdaNombre);
        fila.appendChild(celdaEdad);
        fila.appendChild(celdaAcciones);
        tbody.appendChild(fila);
    });
}

function actualizarResumenDesdeServidor(lista) {
    const total = document.querySelector("#total-alumnos");
    const promedio = document.querySelector("#promedio-general");
    const ultimo = document.querySelector("#ultimo-alumno");
    if (!total || !promedio || !ultimo) {
        return;
    }

    total.textContent = lista.length;

    if (lista.length === 0) {
        promedio.textContent = "—";
        ultimo.textContent = "—";
        return;
    }

    const sumaEdades = lista.reduce((acumulado, alumno) => acumulado + Number(alumno.edad), 0);
    promedio.textContent = (sumaEdades / lista.length).toFixed(1);
    ultimo.textContent = lista[lista.length - 1].nombre;
}

function mostrarMensajeFormulario(texto, esError) {
    if (!resultadoFormulario) {
        return;
    }

    resultadoFormulario.textContent = texto;
    resultadoFormulario.classList.toggle("error", esError);
}

function mostrarBotonCancelar(visible) {
    if (!formulario) {
        return;
    }

    if (!btnCancelar) {
        btnCancelar = document.querySelector("#btn-cancelar-edicion");

        if (!btnCancelar) {
            btnCancelar = document.createElement("button");
            btnCancelar.type = "button";
            btnCancelar.id = "btn-cancelar-edicion";
            btnCancelar.textContent = "Cancelar";
            btnCancelar.style.marginLeft = "0.5rem";

            const botonEnviar = formulario.querySelector("button[type=submit]");
            if (botonEnviar) {
                botonEnviar.insertAdjacentElement("afterend", btnCancelar);
            } else {
                formulario.appendChild(btnCancelar);
            }

            btnCancelar.addEventListener("click", () => {
                formulario.reset();
                salirModoEdicion();
                if (tablaEstado) {
                    tablaEstado.textContent = "Edición cancelada.";
                }
            });
        }
    }

    btnCancelar.style.display = visible ? "inline-block" : "none";
}

function salirModoEdicion() {
    modoEdicion = false;
    matriculaEditando = null;

    const matriculaInput = document.querySelector("#matricula");
    if (matriculaInput) {
        matriculaInput.readOnly = false;
    }

    const botonEnviar = formulario ? formulario.querySelector("button[type=submit]") : null;
    if (botonEnviar) {
        botonEnviar.textContent = "Registrar";
    }

    mostrarBotonCancelar(false);
}

function editarAlumno(matricula) {
    if (!tbody || !formulario) {
        return;
    }

    const fila = [...tbody.querySelectorAll("tr")].find(
        (tr) => tr.children[0]?.textContent === matricula
    );
    if (!fila) {
        return;
    }

    const nombreInput = document.querySelector("#nombre");
    const edadInput = document.querySelector("#edad");
    const matriculaInput = document.querySelector("#matricula");
    if (!nombreInput || !edadInput || !matriculaInput) {
        return;
    }

    nombreInput.value = fila.children[1].textContent;
    edadInput.value = fila.children[2].textContent;
    matriculaInput.value = matricula;

    const correoInput = document.querySelector("#correo");
    if (correoInput) {
        correoInput.value = "";
    }

    modoEdicion = true;
    matriculaEditando = matricula;

    const botonEnviar = formulario.querySelector("button[type=submit]");
    if (botonEnviar) {
        botonEnviar.textContent = "Guardar cambios";
    }

    matriculaInput.readOnly = true;
    mostrarBotonCancelar(true);
}

async function eliminarAlumno(matricula) {
    if (!confirm("¿Eliminar al alumno con matrícula " + matricula + "?")) {
        return;
    }

    try {
        const respuesta = await fetch("/api/alumnos/" + encodeURIComponent(matricula), {
            method: "DELETE"
        });
        if (redirigirSiNoAutenticado(respuesta)) {
            return;
        }
        if (!respuesta.ok) {
            throw new Error("HTTP " + respuesta.status);
        }
        await cargarAlumnos();
    } catch (error) {
        console.error(error);
        if (tablaEstado) {
            tablaEstado.textContent = "Error al eliminar: " + error.message;
        }
    }
}

async function consultarApi(boton) {
    const peticionActual = ++ultimaPeticion;
    const endpoint = boton.dataset.endpoint;

    boton.disabled = true;
    if (resultado) {
        resultado.textContent = "Cargando…";
    }

    try {
        const respuesta = await fetch(endpoint, { method: "GET" });
        if (redirigirSiNoAutenticado(respuesta)) {
            return;
        }
        if (!respuesta.ok) {
            throw new Error("Error: HTTP " + respuesta.status);
        }

        const texto = await respuesta.text();
        if (peticionActual !== ultimaPeticion) {
            return;
        }

        if (resultado) {
            resultado.textContent = texto;
        }
    } catch (error) {
        if (peticionActual !== ultimaPeticion) {
            return;
        }

        if (resultado) {
            resultado.textContent = error.message;
        }
    } finally {
        boton.disabled = false;
    }
}

if (tbody) {
    tbody.addEventListener("click", (evento) => {
        const boton = evento.target.closest("button[data-accion]");
        if (!boton) {
            return;
        }

        const matricula = boton.dataset.matricula;
        const accion = boton.dataset.accion;

        if (accion === "editar") {
            editarAlumno(matricula);
        }
        if (accion === "eliminar") {
            eliminarAlumno(matricula);
        }
    });
}

if (formulario) {
    formulario.addEventListener("submit", async (evento) => {
        evento.preventDefault();

        const datos = {
            nombre: document.querySelector("#nombre").value.trim(),
            edad: Number(document.querySelector("#edad").value),
            matricula: document.querySelector("#matricula").value.trim()
        };

        if (!datos.nombre || !Number.isInteger(datos.edad) || datos.edad <= 0 || !datos.matricula) {
            mostrarMensajeFormulario("Completa nombre, edad y matrícula.", true);
            return;
        }

        const url = modoEdicion
            ? "/api/alumnos/" + encodeURIComponent(matriculaEditando)
            : "/api/alumnos";
        const method = modoEdicion ? "PUT" : "POST";
        const botonEnviar = formulario.querySelector("button[type=submit]");

        if (botonEnviar) {
            botonEnviar.disabled = true;
            botonEnviar.textContent = "Guardando...";
        }
        mostrarMensajeFormulario("Guardando...", false);

        try {
            const respuesta = await fetch(url, {
                method: method,
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify(datos)
            });

            const texto = await respuesta.text();
            if (redirigirSiNoAutenticado(respuesta)) {
                return;
            }
            if (!respuesta.ok) {
                throw new Error(texto || "HTTP " + respuesta.status);
            }

            mostrarMensajeFormulario("Servidor respondió: " + texto, false);
            salirModoEdicion();
            formulario.reset();
            await cargarAlumnos();
        } catch (error) {
            mostrarMensajeFormulario("Error: " + error.message, true);
        } finally {
            if (botonEnviar) {
                botonEnviar.disabled = false;
                if (modoEdicion) {
                    botonEnviar.textContent = "Guardar cambios";
                }
            }
        }
    });
}

const formLogin = document.querySelector("#form-login");

if (formLogin) {
    formLogin.addEventListener("submit", async (evento) => {
        evento.preventDefault();

        const mensaje = document.querySelector("#login-mensaje");
        const boton = document.querySelector("#btn-login");
        const campoUsuario = document.querySelector("#usuario");
        const campoContrasena = document.querySelector("#contrasena");
        if (!mensaje || !boton || !campoUsuario || !campoContrasena) {
            return;
        }

        const datos = {
            usuario: campoUsuario.value.trim(),
            contrasena: campoContrasena.value
        };

        if (!datos.usuario || !datos.contrasena) {
            mensaje.textContent = "Completa usuario y contraseña.";
            mensaje.className = "mensaje error";
            return;
        }

        boton.disabled = true;
        mensaje.textContent = "Verificando...";
        mensaje.className = "mensaje";

        try {
            const respuesta = await fetch("/api/login", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify(datos)
            });

            let cuerpo = {};
            try {
                cuerpo = await respuesta.json();
            } catch (error) {
                cuerpo = {};
            }

            if (!respuesta.ok) {
                if (respuesta.status === 401) {
                    mensaje.textContent = "Usuario o contraseña incorrectos.";
                } else if (respuesta.status === 429) {
                    mensaje.textContent = "Demasiados intentos fallidos. Intenta de nuevo en unos minutos.";
                } else if (respuesta.status === 400) {
                    mensaje.textContent = "Completa usuario y contraseña.";
                } else if (respuesta.status === 415 || respuesta.status === 405) {
                    mensaje.textContent = "No se pudo enviar la solicitud.";
                } else if (respuesta.status === 500) {
                    mensaje.textContent = "Error del servidor. Intenta de nuevo.";
                } else {
                    mensaje.textContent = "No se pudo iniciar sesión.";
                }
                mensaje.className = "mensaje error";
                campoContrasena.value = "";
                return;
            }

            if (!cuerpo.ok) {
                mensaje.textContent = "No se pudo iniciar sesión.";
                mensaje.className = "mensaje error";
                campoContrasena.value = "";
                return;
            }

            mensaje.textContent = "Bienvenido, " + (cuerpo.nombre || cuerpo.usuario || "usuario");
            mensaje.className = "mensaje exito";

            sessionStorage.setItem("usuario", cuerpo.usuario || "");
            sessionStorage.setItem("rol", cuerpo.rol || "");

            const rutasPorRol = {
                alumno: "/panel-alumno.html",
                maestro: "/panel-maestro.html",
                admin: "/panel-admin.html",
                bibliotecario: "/panel-bibliotecario.html"
            };
            setTimeout(() => {
                window.location.href = rutasPorRol[cuerpo.rol] || "/panel-alumno.html";
            }, 800);
        } catch (error) {
            mensaje.textContent = "No se pudo conectar con el servidor";
            mensaje.className = "mensaje error";
            campoContrasena.value = "";
        } finally {
            boton.disabled = false;
        }
    });
}

if (btnActualizar) {
    btnActualizar.addEventListener("click", cargarAlumnos);
}

document.addEventListener("DOMContentLoaded", () => {
    document.querySelectorAll("[data-js]").forEach((elemento) => {
        elemento.textContent = "JavaScript cargado correctamente.";
    });

    document.querySelectorAll("[data-endpoint]").forEach((boton) => {
        boton.addEventListener("click", () => consultarApi(boton));
    });
});

if (tbody) {
    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", cargarAlumnos);
    } else {
        cargarAlumnos();
    }
}

function aplicarVisibilidadPorRol(rol) {
    if (!rol) {
        return;
    }
    document.querySelectorAll("[data-rol]").forEach((el) => {
        const permitidos = el.dataset.rol.split(",").map((r) => r.trim());
        if (!permitidos.includes(rol)) {
            el.style.display = "none";
        }
    });
}

async function verificarPerfil() {
    const nombre = document.querySelector("#usuario-nombre");
    const rol = document.querySelector("#usuario-rol");
    const rolGuardado = sessionStorage.getItem("rol");
    if (rolGuardado) {
        aplicarVisibilidadPorRol(rolGuardado);
    }
    if (!nombre || !rol) {
        return;
    }

    try {
        const respuesta = await fetch("/api/perfil");
        if (redirigirSiNoAutenticado(respuesta)) {
            return;
        }
        if (!respuesta.ok) {
            throw new Error("HTTP " + respuesta.status);
        }

        const datos = await respuesta.json();
        nombre.textContent = datos.usuario;
        rol.textContent = datos.rol;
        sessionStorage.setItem("usuario", datos.usuario || "");
        sessionStorage.setItem("rol", datos.rol || "");
        aplicarVisibilidadPorRol(datos.rol);
    } catch (error) {
        console.error(error);
    }
}

verificarPerfil();

const botonLogout = document.querySelector("#btn-logout");
if (botonLogout) {
    botonLogout.addEventListener("click", async () => {
        try {
            await fetch("/api/logout", { method: "POST" });
        } catch (error) {
            console.error(error);
        }
        sessionStorage.clear();
        window.location.href = "/login.html";
    });
}

const btnVerCalificaciones = document.querySelector("#btn-ver-calificaciones");
const salidaPermisos = document.querySelector("#resultado-permisos");
if (btnVerCalificaciones && salidaPermisos) {
    btnVerCalificaciones.addEventListener("click", async () => {
        salidaPermisos.textContent = "Consultando /api/calificaciones...";
        try {
            const resp = await fetch("/api/calificaciones");
            if (redirigirSiNoAutenticado(resp)) return;
            const datos = await resp.json().catch(() => ({}));
            if (resp.status === 403) {
                salidaPermisos.textContent = "Acceso denegado (403): " + (datos.error || "Sin permiso");
                salidaPermisos.classList.add("error");
                return;
            }
            salidaPermisos.classList.remove("error");
            salidaPermisos.textContent = JSON.stringify(datos, null, 2);
        } catch (err) {
            salidaPermisos.textContent = "Error: " + err.message;
        }
    });
}

const formCalificacion = document.querySelector("#form-calificacion");
if (formCalificacion && salidaPermisos) {
    formCalificacion.addEventListener("submit", async (e) => {
        e.preventDefault();
        const datos = {
            alumno: document.querySelector("#calif-alumno").value.trim(),
            materia: document.querySelector("#calif-materia").value.trim(),
            calificacion: Number(document.querySelector("#calif-valor").value)
        };
        try {
            const resp = await fetch("/api/calificaciones", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify(datos)
            });
            if (redirigirSiNoAutenticado(resp)) return;
            const body = await resp.json().catch(() => ({}));
            if (resp.status === 403) {
                salidaPermisos.textContent = "Acceso denegado (403): " + (body.error || "Sin permiso");
                salidaPermisos.classList.add("error");
                return;
            }
            if (!resp.ok) {
                salidaPermisos.textContent = "Error (" + resp.status + "): " + (body.error || "Fallo");
                salidaPermisos.classList.add("error");
                return;
            }
            salidaPermisos.classList.remove("error");
            salidaPermisos.textContent = "Calificación registrada: " + JSON.stringify(body);
            formCalificacion.reset();
        } catch (err) {
            salidaPermisos.textContent = "Error: " + err.message;
        }
    });
}

const btnProbarEliminar = document.querySelector("#btn-probar-eliminar");
if (btnProbarEliminar && salidaPermisos) {
    btnProbarEliminar.addEventListener("click", async () => {
        const objetivo = prompt("Usuario a eliminar vía DELETE /api/eliminarUsuario:");
        if (!objetivo) return;
        try {
            const resp = await fetch("/api/eliminarUsuario", {
                method: "DELETE",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ usuario: objetivo.trim() })
            });
            if (redirigirSiNoAutenticado(resp)) return;
            const body = await resp.json().catch(() => ({}));
            if (resp.status === 403) {
                salidaPermisos.textContent = "Acceso denegado (403): " + (body.error || "Sin permiso");
                salidaPermisos.classList.add("error");
                return;
            }
            salidaPermisos.classList.toggle("error", !resp.ok);
            salidaPermisos.textContent = "HTTP " + resp.status + ": " + JSON.stringify(body);
        } catch (err) {
            salidaPermisos.textContent = "Error: " + err.message;
        }
    });
}
