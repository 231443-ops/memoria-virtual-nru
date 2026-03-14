# Simulador de Memoria Virtual — Algoritmo NRU

Simulador de gestión de memoria virtual implementado en C++, desarrollado para el curso de **Sistemas Operativos** de la UNSAAC.

## ¿Qué simula?

- Traducción de direcciones virtuales a físicas mediante la **MMU**
- Caché de traducciones **TLB** (3 entradas, reemplazo FIFO)
- **Tabla de Páginas** con bits de control P, R y M
- Algoritmo de reemplazo **NRU** (Not Recently Used) con 4 clases
- **Interrupción de reloj** cada 5 accesos (reinicia bit R)

## Modos de ejecución

| Opción | Modo | Descripción |
|--------|------|-------------|
| 1 | Demostración | 4 marcos, 8 accesos predefinidos, explicación paso a paso |
| 2 | Personalizado | Tú eliges marcos, páginas y número de accesos |

## Compilación y ejecución
```bash
g++ programa_NRU.cpp -o simulador.exe
.\simulador.exe
```

## Tiempos de acceso simulados

| Escenario | Tiempo |
|-----------|--------|
| TLB Hit | 110 ns |
| TLB Miss + Page Hit | 210 ns |
| TLB Miss + Page Fault | 100,210 ns |

## Autor

- **Gerald Benjamin Huanto Ayma** — Código: 231443  
- Docente: José Mauro Pillco Quispe  
- UNSAAC — Ingeniería Informática y de Sistemas — 2026
