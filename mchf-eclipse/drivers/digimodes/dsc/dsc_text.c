/* EA2OY fork - a DSC call in words (from LINCE 7300). GPLv3. The fields, from ITU-R M.493 and M.541, following dsc_format.c of
 * x6100_gui (LGPL-2.1-or-later, Copyright (C) 2026 Hany El Imam). Lines of 38 letters at most. */
#include <string.h>
#include "dsc.h"
#include "dsc_countries.h"

static void mas(char *l, const char *s)                  /* anade, sin pasarse de 38 */
{
    uint32_t n = (uint32_t)strlen(l);
    while (*s && n < 38u)
        l[n++] = *s++;
    l[n] = 0;
}

static void num(char *l, uint32_t v)
{
    char b[12];
    uint32_t k = sizeof b - 1u;
    b[k] = 0;
    do { b[--k] = (char)('0' + v % 10u); v /= 10u; } while (v);
    mas(l, b + k);
}

static int eos(int v) { return v == 117 || v == 122 || v == 127; }
static int formato(int v) { return v == 102 || v == 112 || v == 114 || v == 116 || v == 120 || v == 123; }

static void cifras(const int *s, uint32_t n, char *d)    /* dos por caracter; ?? si no se lee */
{
    for (uint32_t i = 0; i < n; i++) {
        const int ok = s[i] >= 0 && s[i] <= 99;
        *d++ = ok ? (char)('0' + s[i] / 10) : '?';
        *d++ = ok ? (char)('0' + s[i] % 10) : '?';
    }
    *d = 0;
}

static const char *nombre_pais(const char *t)
{
    uint32_t v = 0;
    for (uint32_t i = 0; i < 3u; i++) {
        if (t[i] < '0' || t[i] > '9')
            return "";
        v = v * 10u + (uint32_t)(t[i] - '0');
    }
    for (uint32_t i = 0; i < sizeof mids / sizeof *mids; i++)
        if (mids[i].mid == v)
            return pais[mids[i].p];
    return "";
}

/* "BARCO 224123456 ESPANA" */
static void estacion(char *l, const int *s, uint32_t grupo)
{
    char d[12];
    const char *mid = d;
    cifras(s, 5, d);
    d[9] = 0;
    if (d[0] == '0' && d[1] == '0') { mas(l, "COSTERA "); mid = d + 2; }
    else if (grupo || d[0] == '0') { mas(l, "GRUPO "); mid = d + 1; }
    else if (!strncmp(d, "111", 3)) { mas(l, "AVION SAR "); mid = d + 3; }
    else if (d[0] == '9' && d[1] == '7') { mas(l, "RADIOBALIZA "); mid = ""; }
    else { mas(l, "BARCO "); mid = d[0] == '9' ? d + 2 : d[0] == '8' ? d + 1 : d; }
    mas(l, d);
    if (mid[0]) {
        const char *const p = nombre_pais(mid);
        if (p[0]) { mas(l, " "); mas(l, p); }
    }
}

static const char *motivo(int v)
{
    switch (v) {
    case 100: return "INCENDIO O EXPLOSION";
    case 101: return "INUNDACION";
    case 102: return "ABORDAJE";
    case 103: return "VARADA";
    case 104: return "ESCORA, PELIGRO DE VUELCO";
    case 105: return "SE HUNDE";
    case 106: return "SIN GOBIERNO, A LA DERIVA";
    case 107: return "MOTIVO SIN INDICAR";
    case 108: return "ABANDONAN EL BARCO";
    case 109: return "PIRATERIA O ROBO ARMADO";
    case 110: return "HOMBRE AL AGUA";
    case 112: return "RADIOBALIZA ACTIVADA";
    default:  return "MOTIVO ILEGIBLE";
    }
}

static const char *orden(int v)
{
    switch (v) {
    case 100: case 101: return "VOZ POR VHF";
    case 103: return "COMPROBAR SI OYE";
    case 104: return "NO PUEDE ATENDER";
    case 105: return "FIN DE LLAMADA";
    case 106: return "DATOS";
    case 109: return "LLAMADA PARA VOZ";
    case 110: return "ACUSE DE SOCORRO";
    case 112: return "SOCORRO RETRANSMITIDO";
    case 113: case 115: return "LLAMADA PARA TELEX";
    case 118: return "PRUEBA";
    case 121: return "POSICION";
    case 126: return "SIN MAS DATOS";
    default:  return "LLAMADA";
    }
}

/* cinco caracteres: cuadrante, latitud y longitud. Y dos mas con la hora, si hay */
static int posicion(char *l, const int *s, const int *h)
{
    char d[12];
    cifras(s, 5, d);
    if (strchr(d, '?') || !strcmp(d, "9999999999"))
        return 0;
    char t[] = "00 00.N 000 00.W";
    memcpy(t, d + 1, 2); memcpy(t + 3, d + 3, 2); memcpy(t + 8, d + 5, 3); memcpy(t + 12, d + 8, 2);
    t[5] = t[14] = '\'';
    t[6] = d[0] == '0' || d[0] == '1' ? 'N' : 'S';
    t[15] = d[0] == '0' || d[0] == '2' ? 'E' : 'W';
    if (d[0] > '3' || memcmp(d + 1, "90", 2) > 0 || d[3] > '5' || memcmp(d + 5, "180", 3) > 0 || d[8] > '5')
        return 0;
    mas(l, "EN ");
    mas(l, t);
    if (h && h[0] >= 0 && h[0] < 24 && h[1] >= 0 && h[1] < 60) {
        cifras(h, 2, d);
        char u[] = "  00:00 UTC";
        memcpy(u + 2, d, 2); memcpy(u + 5, d + 2, 2);
        mas(l, u);
    }
    return 1;
}

/* una frecuencia o canal en s, con n caracteres: escribe y devuelve cuantos usa; *hay: si dice algo */
static uint32_t frecuencia(char *l, const int *s, uint32_t n, uint32_t *hay)
{
    char d[12];
    const uint32_t cuatro = n >= 4u && s[0] >= 40 && s[0] <= 49, k = cuatro ? 4u : n < 3u ? n : 3u;
    *hay = 0;
    if (k < 3u)
        return k;
    cifras(s, k, d);
    if (strchr(d, '?'))
        return k;
    uint32_t v = 0;
    for (const char *p = d + 1; *p; p++)
        v = v * 10u + (uint32_t)(*p - '0');
    if (d[0] <= '2') {                                   /* cientos de Hz */
        v += (uint32_t)(d[0] - '0') * 100000u;
        num(l, v / 10u); mas(l, "."); num(l, v % 10u); mas(l, " kHz");
    } else if (cuatro) {                                 /* decenas de Hz */
        num(l, v / 100u); mas(l, "."); num(l, v / 10u % 10u); num(l, v % 10u); mas(l, " kHz");
    } else if (d[0] == '3') {
        mas(l, "CANAL "); num(l, v);
    } else if (d[0] == '9') {
        mas(l, "CANAL VHF "); num(l, v % 1000u);
    } else {
        return k;
    }
    *hay = 1;
    return k;
}

static const char *voz_de(uint32_t canal)                /* la de socorro que va con cada canal DSC */
{
    switch (canal) {
    case 2187500:  return "2182.0 kHz";
    case 4207500:  return "4125.0 kHz";
    case 6312000:  return "6215.0 kHz";
    case 8414500:  return "8291.0 kHz";
    case 12577000: return "12290.0 kHz";
    case 16804500: return "16420.0 kHz";
    default:       return 0;
    }
}

uint32_t Dsc_Text(const dsc_message_t *m, uint32_t canal, char l[DSC_LINES][39], uint32_t *clase)
{
    static const char *const clases[4] = { "RUTINA", "SEGURIDAD", "URGENCIA", "SOCORRO" };
    int s[DSC_MAX_SYMBOLS + 16];                         /* lo que falte al final, ilegible */
    uint32_t j = 2, k = 0, hay = 0;
    for (uint32_t i = 0; i < sizeof s / sizeof *s; i++)
        s[i] = (int)i < m->n ? m->sym[i] : -1;
    memset(l, 0, DSC_LINES * 39u);
    const int f = formato(s[0]) ? s[0] : s[1];
    if (formato(s[0]) && !formato(s[1]) && s[1] >= 0 && s[1] <= 99 && s[2] >= 0 && s[2] <= 99 && s[6] > 99)
        j = 1;                                           /* solo ha llegado una de las dos copias del formato */
    if (f == 112) {                                      /* alerta de socorro */
        *clase = DSC_DISTRESS;
        mas(l[0], clases[3]); mas(l[0], ": "); mas(l[0], motivo(s[j + 5u]));
        mas(l[1], "DE "); estacion(l[1], s + j, 0);
        k = 2;
        k += (uint32_t)posicion(l[k], s + j + 6u, s + j + 11u);
        const int sigue = s[j + 13u];
        if (sigue == 113 || sigue == 115) {
            mas(l[k++], "SIGUE POR TELEX");
        } else if (voz_de(canal)) {
            mas(l[k], "SIGUE POR VOZ EN "); mas(l[k++], voz_de(canal));
        }
    } else {
        k = 2;
        if (f == 116) {
            mas(l[2], "A TODOS LOS BARCOS");
        } else if (f == 102) {
            char d[12];
            cifras(s + j, 5, d);
            mas(l[2], "A LA ZONA ");
            char t[] = "00N 000W ";
            memcpy(t, d + 1, 2); memcpy(t + 4, d + 3, 3);
            t[2] = d[0] == '0' || d[0] == '1' ? 'N' : 'S';
            t[7] = d[0] == '0' || d[0] == '2' ? 'E' : 'W';
            mas(l[2], t);
            char g[] = "(00x00)";
            memcpy(g + 1, d + 6, 2); memcpy(g + 4, d + 8, 2);
            mas(l[2], g);
            j += 5u;
        } else {
            mas(l[2], "A "); estacion(l[2], s + j, f == 114);
            j += 5u;
        }
        k++;
        const int cat = s[j++];
        const uint32_t de = j;
        *clase = cat == 112 ? DSC_DISTRESS : cat == 110 ? DSC_URGENCY : cat == 108 ? DSC_SAFETY : DSC_ROUTINE;
        mas(l[1], "DE "); estacion(l[1], s + j, 0);
        j += 5u;
        const int tc1 = s[j++];
        mas(l[0], clases[*clase]); mas(l[0], ": ");
        if (*clase == DSC_DISTRESS && (tc1 == 110 || tc1 == 112)) {
            const uint32_t suyo = tc1 == 110 && s[de] >= 0 && !memcmp(s + j, s + de, 5u * sizeof *s);
            mas(l[0], suyo ? "FALSA ALARMA, ANULADA" : orden(tc1));
            if (!suyo) {
                mas(l[k], "EN PELIGRO ");
                if (s[j] == 126) mas(l[k], "SIN IDENTIFICAR");
                else estacion(l[k], s + j, 0);
                k++;
                mas(l[k++], motivo(s[j + 5u]));
                k += (uint32_t)posicion(l[k], s + j + 6u, s + j + 11u);
            }
        } else {
            uint32_t e = j;
            mas(l[0], orden(tc1));
            while (e < (uint32_t)m->n && !eos(s[e])) e++;
            if (e < (uint32_t)m->n && s[e] == 122)
                mas(l[0], ", RESPUESTA");
            j++;                                         /* segunda orden */
            if (s[j] == 55 && e >= j + 6u) {             /* una posicion en lugar de las frecuencias */
                k += (uint32_t)posicion(l[k], s + j + 1u, e >= j + 8u ? s + j + 6u : 0);
            } else if (e > j) {
                char a[39] = "", b[39] = "";
                uint32_t ha, hb = 0;
                const uint32_t n = frecuencia(a, s + j, e - j, &ha);
                frecuencia(b, s + j + n, e - j - n, &hb);
                if (ha || hb) {
                    const uint32_t una = !hb || !ha || !strcmp(a, b);
                    mas(l[k], una ? "EN " : "RECIBE EN "); mas(l[k++], ha ? a : b);
                    if (!una) { mas(l[k], "TRANSMITE EN "); mas(l[k++], b); }
                    hay = 1;
                }
            }
            if (!hay && tc1 == 109 && *clase != DSC_ROUTINE && voz_de(canal)) {
                mas(l[k], "SIGUE POR VOZ EN "); mas(l[k++], voz_de(canal));
            }
        }
    }
    if (!m->verified)
        mas(l[k++], "SIN COMPROBAR: PUEDE TENER ERRORES");
    return k;
}
