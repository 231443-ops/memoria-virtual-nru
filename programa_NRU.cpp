#include <iostream>
#include <vector>
#include <iomanip>
#include <random>
#include <algorithm>
#include <map>
#include <string> // <--- LIBRERIA AGREGADA AQUI

using namespace std;

// ==========================================
// CONFIGURACION DE ARQUITECTURA DEL SISTEMA
// ==========================================
const int PAGE_SIZE = 256;          
const int TLB_SIZE = 3;             
const int CLOCK_INTERRUPT = 5;      
const int PTBR_ADDRESS = 0x00A0000; 

const int TIME_TLB = 10;
const int TIME_RAM = 100;
const int TIME_DISK = 100000;

struct PageTableEntry {
    int frame = -1;
    bool present = false;    
    bool referenced = false; 
    bool modified = false;   
};

struct TLBEntry {
    int v_page = -1;
    int p_frame = -1;
    bool valid = false;
};

struct TraceRecord {
    int instruction;
    int page;
    string operation;
    string result;
    int time_ns;
};

class SystemMemoryOS {
private:
    int numFrames; 
    map<int, PageTableEntry> pageTable;
    vector<int> physicalRAM; 
    vector<TLBEntry> tlb;            
    
    int totalAccesses = 0, tlbHits = 0, tlbMisses = 0, pageFaults = 0, diskWrites = 0;
    mt19937 rng;

public:
    bool silentMode = false; 
    vector<TraceRecord> traceHistory; 

    SystemMemoryOS(int frames) : numFrames(frames), physicalRAM(frames, -1), tlb(TLB_SIZE) {
        rng.seed(random_device()());
    }

    void resetSystem() {
        pageTable.clear();
        physicalRAM.assign(numFrames, -1);
        tlb.assign(TLB_SIZE, TLBEntry());
        totalAccesses = 0; tlbHits = 0; tlbMisses = 0; pageFaults = 0; diskWrites = 0;
        traceHistory.clear();
    }

    void printHardwareState(int v_page) {
        if(silentMode) return;
        cout << "\n  [ESTADO DEL HARDWARE MMU]\n";
        cout << "  +-- TLB (Cache de Traduccion) --+\n";
        for (int i = 0; i < TLB_SIZE; i++) {
            if (tlb[i].valid)
                cout << "  | Entrada " << i << ": Pag " << setw(2) << tlb[i].v_page << " -> Marco " << tlb[i].p_frame << " |\n";
            else
                cout << "  | Entrada " << i << ": [   Vacia   ]     |\n";
        }
        cout << "  +-------------------------------+\n";
        cout << "  -> Registro PTBR apunta a Dir Fisica: 0x" << hex << PTBR_ADDRESS << dec << "\n";
    }

    void printFullPageTable() {
        if(silentMode) return;
        cout << "\n================= TABLA DE PAGINAS DEL SO EN RAM =================\n";
        cout << "| Pagina Virtual | Marco Fisico | Presente (P) | Ref (R) | Mod (M) |\n";
        cout << "|----------------|--------------|--------------|---------|---------|\n";
        for (auto const& [page, entry] : pageTable) {
            if (entry.present) {
                cout << "|      " << setw(4) << page << "      |      " << setw(4) << entry.frame 
                     << "      |      " << entry.present << "       |    " << entry.referenced 
                     << "    |    " << entry.modified << "    |\n";
            }
        }
        cout << "==================================================================\n";
        
        cout << "\n[ESTADO DE RAM FISICA]: [ ";
        for(int i=0; i<numFrames; i++) {
            if(physicalRAM[i] == -1) cout << "Libre ";
            else cout << "P" << physicalRAM[i] << " ";
        }
        cout << "]\n\n";
    }

    void triggerClockInterrupt() {
        if(!silentMode) cout << "\n >>> [INTERRUPCION DE RELOJ DEL SO] <<< Limpiando bits de Referencia (R=0)...\n\n";
        for (auto& pair : pageTable) {
            pair.second.referenced = false;
        }
    }

    void handlePageFault(int pageNumber, bool isWrite) {
        pageFaults++;
        if(!silentMode) {
            cout << "\n  !!! [TRAP AL SO] PAGE FAULT GENERADO !!!\n";
            cout << "  -> El SO toma el control para traer la pagina " << pageNumber << " del disco.\n";
        }
        
        int frameToUse = -1;

        for (int i = 0; i < numFrames; i++) {
            if (physicalRAM[i] == -1) {
                frameToUse = i;
                break;
            }
        }

        if (frameToUse == -1) {
            if(!silentMode) {
                cout << "\n  [SO] Memoria RAM llena. Invocando Algoritmo de Reemplazo NRU...\n";
            }
            
            vector<int> c0, c1, c2, c3;
            for (int page : physicalRAM) {
                PageTableEntry& e = pageTable[page];
                if (!e.referenced && !e.modified) c0.push_back(page);
                else if (!e.referenced && e.modified) c1.push_back(page);
                else if (e.referenced && !e.modified) c2.push_back(page);
                else c3.push_back(page);
            }

            if(!silentMode) {
                cout << "\n  [NRU] Clasificando paginas en memoria:\n";
                cout << "  - Clase 0 (R=0, M=0): " << c0.size() << " paginas\n";
                cout << "  - Clase 1 (R=0, M=1): " << c1.size() << " paginas\n";
                cout << "  - Clase 2 (R=1, M=0): " << c2.size() << " paginas\n";
                cout << "  - Clase 3 (R=1, M=1): " << c3.size() << " paginas\n";
            }

            int victimPage = -1;
            if (!c0.empty()) victimPage = c0[0]; 
            else if (!c1.empty()) victimPage = c1[0];
            else if (!c2.empty()) victimPage = c2[0];
            else if (!c3.empty()) victimPage = c3[0];

            PageTableEntry& victimEntry = pageTable[victimPage];
            frameToUse = victimEntry.frame;

            if(victimEntry.modified) {
                diskWrites++;
                if(!silentMode) cout << "  -> [SO] La pagina victima (" << victimPage << ") tiene el bit M=1. Escribiendo al disco (Page Out)...\n";
            }

            if(!silentMode) {
                cout << "  *** [NRU DECISION] Pagina " << victimPage << " de la clase mas baja desalojada. Liberando marco " << frameToUse << ". ***\n";
                cout << "\n[PAUSA] Revisa el proceso del SO y la clasificacion. Presiona ENTER para continuar...";
                string dummy;
                getline(cin, dummy); 
            }
            
            victimEntry.present = false;
            
            for(int i=0; i<TLB_SIZE; i++) {
                if(tlb[i].valid && tlb[i].v_page == victimPage) tlb[i].valid = false;
            }
        }

        if(!silentMode) cout << "  -> [SO] Cargando pagina " << pageNumber << " en el marco " << frameToUse << "...\n";
        physicalRAM[frameToUse] = pageNumber;
        pageTable[pageNumber].frame = frameToUse;
        pageTable[pageNumber].present = true;
        pageTable[pageNumber].referenced = true;
        pageTable[pageNumber].modified = isWrite;
    }

    void updateTLB(int v_page, int p_frame) {
        for(int i = TLB_SIZE - 1; i > 0; i--) {
            tlb[i] = tlb[i-1];
        }
        tlb[0] = {v_page, p_frame, true};
    }

    void mmuTranslateAndAccess(int virtualAddress, bool isWrite) {
        totalAccesses++;
        if (totalAccesses % CLOCK_INTERRUPT == 0) triggerClockInterrupt();

        int pageNumber = virtualAddress / PAGE_SIZE;
        int offset = virtualAddress % PAGE_SIZE;
        
        string statusResult = "";
        int timeTaken = 0;

        if(!silentMode) {
            cout << "\n-------------------------------------------------------------------\n";
            cout << "[CPU] Instruccion #" << totalAccesses << " | Dir Virtual: 0x" << hex << virtualAddress << dec 
                 << " | Op: " << (isWrite ? "Escritura (WR)" : "Lectura (RD)  ") << "\n";
            cout << "[MMU] Dividiendo direccion: Pagina " << pageNumber << " | Offset " << offset << "\n";
            
            printHardwareState(pageNumber);
            printFullPageTable(); 
        }

        bool tlbHit = false;
        int physicalFrame = -1;
        
        for(int i=0; i<TLB_SIZE; i++) {
            if(tlb[i].valid && tlb[i].v_page == pageNumber) {
                tlbHit = true;
                physicalFrame = tlb[i].p_frame;
                break;
            }
        }

        if (tlbHit) {
            tlbHits++;
            statusResult = "TLB HIT";
            timeTaken = TIME_TLB + TIME_RAM; 
            if(!silentMode) cout << "  -> [MMU] TLB HIT! Traduccion rapida. Marco Fisico: " << physicalFrame << "\n";
        } else {
            tlbMisses++;
            if(!silentMode) cout << "  -> [MMU] TLB MISS! Usando PTBR para acceder a la Tabla de Paginas en memoria...\n";

            if (!pageTable[pageNumber].present) {
                statusResult = "PAGE FAULT";
                timeTaken = TIME_TLB + TIME_RAM + TIME_DISK + TIME_RAM; 
                handlePageFault(pageNumber, isWrite);
                physicalFrame = pageTable[pageNumber].frame;
            } else {
                statusResult = "PAGE HIT";
                timeTaken = TIME_TLB + TIME_RAM + TIME_RAM; 
                physicalFrame = pageTable[pageNumber].frame;
                if(!silentMode) cout << "  -> [MMU] PAGE HIT. Pagina " << pageNumber << " encontrada en el marco " << physicalFrame << "\n";
            }

            updateTLB(pageNumber, physicalFrame);
        }

        pageTable[pageNumber].referenced = true;
        if (isWrite) pageTable[pageNumber].modified = true;
        
        if(silentMode) {
            traceHistory.push_back({totalAccesses, pageNumber, isWrite ? "Writing" : "Reading", statusResult, timeTaken});
        }

        if(!silentMode) {
            int physicalAddress = (physicalFrame * PAGE_SIZE) + offset;
            cout << "[MMU EXITOSO] -> Direccion Fisica calculada: 0x" << hex << physicalAddress << dec << "\n";
            cout << "Tiempo de acceso: " << timeTaken << " ns.\n";
            cout << "-------------------------------------------------------------------\n";
            
            cout << "\nPresiona ENTER para la siguiente instruccion...";
            string dummy;
            getline(cin, dummy);
        }
    }

    void printTraceTable() {
        cout << "\n======================== PLAN DE TRABAJO Y CADENA DE REFERENCIAS ========================\n";
        cout << "  Inst  | Pagina | Operacion | Resultado MMU | Tiempo Acceso (ns) \n";
        cout << "--------|--------|-----------|---------------|--------------------\n";
        
        int limit = min((int)traceHistory.size(), 35); 
        for(int i = 0; i < limit; i++) {
            auto t = traceHistory[i];
            cout << "  " << setw(4) << t.instruction << " |   " 
                 << setw(2) << t.page << "   |  " 
                 << setw(7) << t.operation << "  |   " 
                 << setw(10) << t.result << "  | " 
                 << setw(8) << t.time_ns << " ns \n";
        }
        cout << "--------|--------|-----------|---------------|--------------------\n";
        cout << "* Mostrando los primeros " << limit << " accesos de " << traceHistory.size() << " totales.\n";
        cout << "=========================================================================================\n\n";
    }

    void printFinalMetrics() {
        cout << "\n============== REPORTE FINAL DEL SISTEMA ==============\n";
        cout << "Total Accesos Memoria : " << totalAccesses << "\n";
        cout << "TLB Hits              : " << tlbHits << " (" << fixed << setprecision(2) << ((float)tlbHits/totalAccesses)*100 << "%)\n";
        cout << "TLB Misses            : " << tlbMisses << "\n";
        cout << "Page Faults           : " << pageFaults << "\n";
        cout << "Escrituras a Disco    : " << diskWrites << " (Costosas)\n";
        cout << "=======================================================\n";
    }
};

void runDemoWorkload(SystemMemoryOS& sys) {
    sys.mmuTranslateAndAccess(0x0110, false); 
    sys.mmuTranslateAndAccess(0x0220, true);  
    sys.mmuTranslateAndAccess(0x0330, false); 
    sys.mmuTranslateAndAccess(0x0440, true);  
    sys.mmuTranslateAndAccess(0x0115, false); 
    sys.mmuTranslateAndAccess(0x0225, true);  
    sys.mmuTranslateAndAccess(0x0550, false); 
    sys.mmuTranslateAndAccess(0x0660, true);  
}

void runCustomWorkload(SystemMemoryOS& sys, int numPages, int numAccesses) {
    mt19937 rng(random_device{}());
    uniform_int_distribution<int> pageDist(1, numPages);
    uniform_int_distribution<int> rwDist(0, 1);
    uniform_int_distribution<int> offsetDist(0, 255);

    for (int i = 0; i < numAccesses; i++) {
        int page = pageDist(rng);
        bool isWrite = rwDist(rng) == 1;
        int virtualAddress = (page * PAGE_SIZE) + offsetDist(rng);
        
        sys.mmuTranslateAndAccess(virtualAddress, isWrite);
    }
}

int main() {
    string dummy; // Variable para atrapar los saltos de linea
    int opcion;
    
    cout << "=======================================================\n";
    cout << "       SIMULADOR DE MEMORIA VIRTUAL - ALGORITMO NRU\n";
    cout << "=======================================================\n";
    cout << "1. Ejecutar Demostracion (Ideal para explicar al profesor)\n";
    cout << "2. Modo Personalizado (Tu eliges marcos, paginas y accesos)\n";
    cout << "Seleccione una opcion (1 o 2): ";
    
    // Leemos la opcion de forma segura
    getline(cin, dummy);
    opcion = stoi(dummy); // Convertimos el texto a numero

    if (opcion == 1) {
        SystemMemoryOS systemOS(4);
        
        systemOS.silentMode = true;
        runDemoWorkload(systemOS);
        systemOS.printTraceTable();

        cout << ">> Presiona ENTER para iniciar la simulacion paso a paso... <<";
        getline(cin, dummy);
        cout << "\n\nIniciando Simulacion Detallada...\n";

        systemOS.resetSystem();
        systemOS.silentMode = false;
        runDemoWorkload(systemOS);
        systemOS.printFinalMetrics();

    } else if (opcion == 2) {
        int marcos, paginas, accesos;
        
        cout << "\n--- CONFIGURACION MANUAL ---\n";
        cout << "Cuantos marcos fisicos de RAM desea simular? (Ej. 8): ";
        getline(cin, dummy); marcos = stoi(dummy);
        
        cout << "Cuantas paginas virtuales distintas habra? (Ej. 20): ";
        getline(cin, dummy); paginas = stoi(dummy);
        
        cout << "Cuantas instrucciones aleatorias desea generar? (Ej. 50): ";
        getline(cin, dummy); accesos = stoi(dummy);

        SystemMemoryOS systemOS(marcos);
        
        systemOS.silentMode = true;
        runCustomWorkload(systemOS, paginas, accesos);
        systemOS.printTraceTable();

        cout << ">> Presiona ENTER para iniciar la simulacion profunda paso a paso... <<";
        getline(cin, dummy);
        cout << "\n\nIniciando Simulacion Detallada...\n";

        systemOS.resetSystem();
        systemOS.silentMode = false;
        runCustomWorkload(systemOS, paginas, accesos);
        
        systemOS.printFinalMetrics();
    } else {
        cout << "Opcion no valida. Saliendo del programa.\n";
    }
    
    return 0;
}