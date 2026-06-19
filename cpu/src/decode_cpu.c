#include "decode_cpu.h"

t_instruccion decode(char* linea){
    t_instruccion instru_aux;

    instru_aux.opcode = -1;

    instru_aux.reg1 = -1;
    instru_aux.reg2 = -1;

    instru_aux.valor1 = 0;
    instru_aux.valor2 = 0;

    instru_aux.archivo = NULL;
    instru_aux.nombre_mutex = NULL;

    char** partes = string_split(linea," ");

    if(partes[0]==NULL || partes[0][0] == '\0'){
        log_info(logger, "Error, cadena vacia");
    }
    else{
        instru_aux.opcode = convertir_opcode(partes[0]);
    }

    if(instru_aux.opcode == INIT_PROC){
        if(partes[1] != NULL){
            instru_aux.archivo = strdup(partes[1]);                       // path (string)
        }
        if(partes[2] != NULL && es_numero(partes[2])){
            instru_aux.valor1 = (uint32_t) strtoul(partes[2], NULL, 10);  // prioridad
        }
    }
    else if (instru_aux.opcode == MUTEX_CREATE || instru_aux.opcode == MUTEX_LOCK || instru_aux.opcode == MUTEX_UNLOCK) {
        if (partes[1] != NULL){ 
            instru_aux.nombre_mutex = strdup(partes[1]);// El nombre del Mutex es una cadena (no un registro de CPU)
        } else {
            log_error(logger, "La instrucción de Mutex no contiene un nombre");
        }
    }
    else if(partes[1] != NULL && es_numero(partes[1])){
        instru_aux.valor1 = (uint32_t) strtoul(partes[1], NULL, 10);

        if(partes[2] != NULL && es_numero(partes[2])){
            instru_aux.valor2 = (uint32_t) strtoul(partes[2], NULL, 10);
        }
        else if(partes[2] == NULL){
            //No hace nada
        }
        else{
            log_error(logger, "Objeto desconocido: Segundo parametro");
        }
    }
    else if(partes[1] != NULL && es_registro(partes[1])){
        instru_aux.reg1 = convertir_registro(partes[1]);

        if(partes[2] != NULL && es_numero(partes[2])){
            instru_aux.valor1 = (uint32_t) strtoul(partes[2], NULL, 10);
        }
        else if(partes[2] != NULL && es_registro(partes[2])){
            instru_aux.reg2 = convertir_registro(partes[2]);
        }
        else if(partes[2] == NULL){
            //No hace nada
        }
        else{
            log_info(logger, "Objeto desconocido: Tercer parametro");
        }
    }
    else if(partes[1] == NULL){
        //No hace nada
    }

    string_array_destroy(partes);

    return instru_aux;
}

bool es_numero(char* texto) {

    if(texto == NULL || texto[0] == '\0')
        return false;

    for(int i = 0; texto[i] != '\0'; i++) {

        if(!isdigit(texto[i]))
            return false;
    }

    return true;
}

bool es_registro(char* texto) {

    return isalpha(texto[0]);
}

t_opcode convertir_opcode(char * registro){
   if(strcmp(registro, "NOOP") == 0) {
        return NOOP;
    }

    if(strcmp(registro, "SET") == 0) {
        return SET;
    }

    if(strcmp(registro, "MOV_IN") == 0) {
        return MOV_IN;
    }

    if(strcmp(registro, "MOV_OUT") == 0) {
        return MOV_OUT;
    }

    if(strcmp(registro, "SUM") == 0) {
        return SUM;
    }

    if(strcmp(registro, "SUB") == 0) {
        return SUB;
    }

    if(strcmp(registro, "JNZ") == 0) {
        return JNZ;
    }

    if(strcmp(registro, "COPY_MEM") == 0) {
        return COPY_MEM;
    }

    if(strcmp(registro, "MUTEX_CREATE") == 0) {
        return MUTEX_CREATE;
    }

    if(strcmp(registro, "MUTEX_LOCK") == 0) {
        return MUTEX_LOCK;
    }

    if(strcmp(registro, "MUTEX_UNLOCK") == 0) {
        return MUTEX_UNLOCK;
    }

    if(strcmp(registro, "MEM_ALLOC") == 0) {
        return MEM_ALLOC;
    }

    if(strcmp(registro, "MEM_FREE") == 0) {
        return MEM_FREE;
    }

    if(strcmp(registro, "SLEEP") == 0) {
        return SLEEP;
    }

    if(strcmp(registro, "STDOUT") == 0) {
        return STDOUT;
    }

    if(strcmp(registro, "STDIN") == 0) {
        return STDIN;
    }

    if(strcmp(registro, "INIT_PROC") == 0) {
        return INIT_PROC;
    }

    if(strcmp(registro, "EXIT") == 0) {
        return EXIT;
    }

    else {
        log_error(logger, "Opcode desconocido");
        return -1;
    }
}

t_registro_handler convertir_registro(char* registro) {

    if(strcmp(registro, "PC") == 0)
        return PC;

    if(strcmp(registro, "AX") == 0)
        return AX;

    if(strcmp(registro, "BX") == 0)
        return BX;

    if(strcmp(registro, "CX") == 0)
        return CX;

    if(strcmp(registro, "DX") == 0)
        return DX;

    if(strcmp(registro, "EAX") == 0)
        return EAX;

    if(strcmp(registro, "EBX") == 0)
        return EBX;

    if(strcmp(registro, "ECX") == 0)
        return ECX;

    if(strcmp(registro, "EDX") == 0)
        return EDX;

    if(strcmp(registro, "SI") == 0)
        return SI;

    if(strcmp(registro, "DI") == 0)
        return DI;
    
    else{
        log_error(logger, "Registro desconocido");
        return -1;
    }
    
}
