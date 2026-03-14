#include <iostream>
#include <vector>
#include <iomanip>
#include <random>
#include <algorithm>
#include <map>

using namespace std;

// --- CONFIGURACIÓN DEL SISTEMA ---
const int PAGE_SIZE = 256;          // Tamaño de página en bytes
const int NUM_FRAMES = 16;          // Marcos en memoria física (RAM pequeña para forzar NRU)
const int TLB_SIZE = 4;             // Entradas en el TLB
const int CLOCK_INTERRUPT = 50;     // Ciclos para resetear el bit R

// Estructura de una entrada en la Tabla de Páginas
struct PageTableEntry {
    int frame = -1;
    bool present = false;
    bool referenced = false;
    bool modified = false;
};

class MemorySimulator {
private:
    map<int, PageTableEntry> pageTable;
    vector<int> physicalMemory; // Almacena qué página está en cada marco
    vector<int> tlb;            // TLB simplificado (almacena números de página)
    
    // Métricas
    int totalAccesses = 0;
    int tlbHits = 0;
    int tlbMisses = 0;
    int pageFaults = 0;
    int diskWrites = 0;

    // Generador aleatorio para NRU
    mt19937 rng;

public:
    MemorySimulator() : physicalMemory(NUM_FRAMES, -1) {
        rng.seed(random_device()());
    }

    void resetReferencedBits() {
        cout << "\n[!] INTERRUPCIÓN DE RELOJ: Reseteando bits de Referencia (R=0)...\n";
        for (auto& pair : pageTable) {
            pair.second.referenced = false;
        }
    }

    void handlePageFault(int pageNumber, bool isWrite) {
        pageFaults++;
        int frameToUse = -1;

        // 1. Buscar un marco libre
        for (int i = 0; i < NUM_FRAMES; i++) {
            if (physicalMemory[i] == -1) {
                frameToUse = i;
                break;
            }
        }

        // 2. Si no hay marcos libres, ejecutar NRU
        if (frameToUse == -1) {
            frameToUse = executeNRU();
        }

        // 3. Cargar nueva página
        physicalMemory[frameToUse] = pageNumber;
        pageTable[pageNumber].frame = frameToUse;
        pageTable[pageNumber].present = true;
        pageTable[pageNumber].referenced = true;
        pageTable[pageNumber].modified = isWrite;
    }

    int executeNRU() {
        vector<int> class0, class1, class2, class3;

        // Clasificar las páginas que están actualmente en memoria
        for (int page : physicalMemory) {
            if (page == -1) continue;
            PageTableEntry& entry = pageTable[page];
            if (!entry.referenced && !entry.modified) class0.push_back(page);
            else if (!entry.referenced && entry.modified) class1.push_back(page);
            else if (entry.referenced && !entry.modified) class2.push_back(page);
            else class3.push_back(page);
        }

        cout << "    -> [NRU] Memoria llena. Clasificando páginas...\n";
        cout << "       Clase 0: " << class0.size() << " | Clase 1: " << class1.size() 
             << " | Clase 2: " << class2.size() << " | Clase 3: " << class3.size() << "\n";

        // Seleccionar víctima de la clase más baja disponible
        int victimPage = -1;
        if (!class0.empty()) victimPage = class0[rng() % class0.size()];
        else if (!class1.empty()) victimPage = class1[rng() % class1.size()];
        else if (!class2.empty()) victimPage = class2[rng() % class2.size()];
        else if (!class3.empty()) victimPage = class3[rng() % class3.size()];

        PageTableEntry& victimEntry = pageTable[victimPage];
        
        // Si estaba modificada (sucia), simular escritura a disco
        if (victimEntry.modified) {
            diskWrites++;
            cout << "    -> [NRU] Página víctima " << victimPage << " estaba sucia. Guardando en disco...\n";
        }

        cout << "    -> [NRU] Página " << victimPage << " reemplazada (Estaba en marco " << victimEntry.frame << ").\n";

        // Invalidad la página víctima en la tabla
        victimEntry.present = false;
        
        // Remover del TLB si estaba ahí
        auto it = find(tlb.begin(), tlb.end(), victimPage);
        if (it != tlb.end()) tlb.erase(it);

        return victimEntry.frame;
    }

    void accessMemory(int virtualAddress, bool isWrite) {
        totalAccesses++;
        
        // Simular reloj
        if (totalAccesses % CLOCK_INTERRUPT == 0) {
            resetReferencedBits();
        }

        int pageNumber = virtualAddress / PAGE_SIZE;
        int offset = virtualAddress % PAGE_SIZE;

        cout << "Acceso #" << totalAccesses << " | Dir: 0x" << hex << virtualAddress << dec 
             << " | Op: " << (isWrite ? "Escritura" : "Lectura  ") 
             << " | Pag: " << pageNumber << " | Offset: " << offset << "\n";

        // Consultar TLB
        auto tlbIt = find(tlb.begin(), tlb.end(), pageNumber);
        if (tlbIt != tlb.end()) {
            tlbHits++;
            cout << "  -> TLB HIT!  Físico: 0x" << hex << (pageTable[pageNumber].frame * PAGE_SIZE + offset) << dec << "\n";
        } else {
            tlbMisses++;
            cout << "  -> TLB MISS. Consultando Tabla de Páginas...\n";

            // Consultar Tabla de Páginas
            if (!pageTable[pageNumber].present) {
                cout << "  -> PAGE FAULT! La página " << pageNumber << " no está en RAM.\n";
                handlePageFault(pageNumber, isWrite);
            } else {
                cout << "  -> PAGE HIT. La página " << pageNumber << " ya estaba en RAM.\n";
            }

            // Actualizar TLB (FIFO simple para el TLB)
            if (tlb.size() >= TLB_SIZE) tlb.erase(tlb.begin());
            tlb.push_back(pageNumber);
        }

        // Actualizar bits R y M de la página accedida
        pageTable[pageNumber].referenced = true;
        if (isWrite) pageTable[pageNumber].modified = true;
        
        cout << "------------------------------------------------------\n";
    }

    void printMetrics() {
        cout << "\n========== MÉTRICAS FINALES ==========\n";
        cout << "Total de Accesos a Memoria : " << totalAccesses << "\n";
        cout << "TLB Hits                   : " << tlbHits << "\n";
        cout << "TLB Misses                 : " << tlbMisses << "\n";
        cout << "TLB Hit Ratio              : " << fixed << setprecision(2) 
             << ((float)tlbHits / totalAccesses) * 100 << "%\n";
        cout << "Page Faults                : " << pageFaults << "\n";
        cout << "Escrituras a Disco         : " << diskWrites << "\n";
        cout << "======================================\n";
    }
};

// --- SIMULACIÓN DEL WORKLOAD (MULTIPLICACIÓN DE MATRICES) ---
void runMatrixMultiplicationWorkload(MemorySimulator& sim) {
    // Simularemos matrices de 16x16 enteros (cada entero = 4 bytes)
    // Matriz A empieza en dir 0, B en dir 2000, C en dir 4000
    int matrixSize = 16;
    int baseA = 0, baseB = 2000, baseC = 4000;

    cout << "Iniciando simulacion: Multiplicacion de matrices 16x16...\n\n";

    for (int i = 0; i < matrixSize; i++) {
        for (int j = 0; j < matrixSize; j++) {
            for (int k = 0; k < matrixSize; k++) {
                // Lectura A[i][k]
                int addrA = baseA + (i * matrixSize + k) * 4;
                sim.accessMemory(addrA, false);

                // Lectura B[k][j]
                int addrB = baseB + (k * matrixSize + j) * 4;
                sim.accessMemory(addrB, false);

                // Escritura C[i][j] (simplificado: leemos e inmediatamente escribimos el acumulado)
                int addrC = baseC + (i * matrixSize + j) * 4;
                sim.accessMemory(addrC, true);
            }
        }
    }
}

int main() {
    MemorySimulator simulator;
    runMatrixMultiplicationWorkload(simulator);
    simulator.printMetrics();
    return 0;
}