bits 64
default rel

extern GetProcessHeap, HeapAlloc, HeapFree, GetWindowRect, PostQuitMessage, DefWindowProcW, HeapReAlloc
extern GetStdHandle, WriteFile, GetKeyboardState
extern PushInput, PushInputEvent, PushWindowEvent
extern BroadcastFunc, BroadcastMouseFunc, BroadcastWindowFunc
extern windowshuldclose, minimalized, boundssize
extern NwxAlocateHeap, NwxFreeHeap
extern keys

section .drectve
    db "-export:DefultEvent", 0

section .data
idtable dq 0
rect dq 0
sizechange dq 0 ; addres
adrbox dq 0

section .text
global WindowProc
global init
global destroy
global WindowResizedCallbackImpl
global iboxImpl
global DefultEvent
global FindBinding
global k_MouseDOWN, k_MouseUP, k_MouseMove
global k_WindowSize, k_WindowEnterResize, k_WindowExitResize, k_WindowResize, k_WindowClose

; FindBinding: rcx = TBindingTable*, edx = 32-bit key.
; Returns the matching Entry* in rax, or zero. Entry layout is Key +0,
; padding +4, Func +8, and sizeof(Entry) = 16 on the Win64 target.
FindBinding:
    mov r8, [rcx]           ; TArray::Data
    mov r9d, [rcx+8]        ; TArray::ArrayNum
    test r9d, r9d
    jz .notfound
    test r8, r8
    jz .notfound
    shl r9, 4               ; ArrayNum * sizeof(Entry)
    add r9, r8              ; end pointer
.loop:
    cmp dword [r8], edx
    je .found
    add r8, 16
    cmp r8, r9
    jb .loop
.notfound:
    xor eax, eax
    ret
.found:
    mov rax, r8
    ret

; DefultEvent: rcx = Eventpointer*, rdx = KeyMapfinder*.
; Eventpointer: type +0, code +4, data +8, Timestamp +16.
; KeyMapfinder: Keyboard +0, Mouse +16, Window +32.
DefultEvent:
    test rcx, rcx
    jz defult_return_zero
    test rdx, rdx
    jz defult_return_zero

    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 32             ; Win64 shadow space and 16-byte call alignment
    mov rbx, rcx            ; Eventpointer*
    mov r12, rdx            ; KeyMapfinder*

    movzx eax, byte [rbx]
    cmp eax, 1
    je k_KeyboardDown
    cmp eax, 2
    je k_KeyboardUP
    cmp eax, 3
    je k_MouseDOWN
    cmp eax, 4
    je k_MouseUP
    cmp eax, 5
    je k_MouseMove
    cmp eax, 16
    je k_WindowClose
    cmp eax, 17
    je k_WindowSize
    cmp eax, 20
    je k_WindowEnterResize
    cmp eax, 21
    je k_WindowExitResize
    cmp eax, 22
    je k_WindowResize
    jmp defult_not_found

k_KeyboardDown:
    jmp k_Keyboard
k_KeyboardUP:
k_Keyboard:
    ; code contains KEY/KEY_UP and modifiers; data contains the virtual key.
    movzx eax, byte [rbx+4]
    shl eax, 8
    movzx edx, byte [rbx+8]
    or eax, edx
    mov r14d, eax
    mov rcx, r12            ; Keyboard table is at map +0
    mov edx, r14d
    call FindBinding
    test rax, rax
    jnz .broadcast

    ; CAPSLOCK is optional for keyboard bindings: retry without bit 4.
    test byte [rbx+4], 0x10
    jz defult_not_found
    btr r14d, 12            ; flags bit 4 becomes key bit 12
    mov rcx, r12
    mov edx, r14d
    call FindBinding
    test rax, rax
    jz defult_not_found
.broadcast:
    mov rcx, [rax+8]        ; FUNC*
    call BroadcastFunc
    mov eax, 1
    jmp defult_done

k_MouseDOWN:
    mov r14d, 3
    jmp k_MouseButton
k_MouseUP:
    mov r14d, 4
k_MouseButton:
    ; Mouse key = (event type << 16) | button. Data layout is
    ; button bits 0-15, X bits 16-31, Y bits 32-47.
    shl r14d, 16
    movzx eax, word [rbx+8]
    or r14d, eax
    lea r13, [r12+16]       ; Mouse table
    mov r15, [rbx+8]
    mov rcx, r13
    mov edx, r14d
    call FindBinding
    test rax, rax
    jz defult_not_found
    movsx r8d, word [rbx+10] ; signed X from data bits 16-31
    movsx r9d, word [rbx+12] ; signed Y from data bits 32-47
    mov rcx, [rax+8]        ; FMouseFUNC*
    mov edx, r8d
    mov r8d, r9d
    call BroadcastMouseFunc
    mov eax, 1
    jmp defult_done

k_MouseMove:
    ; MouseMove has no button in its binding key; data is X bits 0-15,
    ; Y bits 16-31.
    mov r14d, 0x00050000
    lea r13, [r12+16]
    mov r15, [rbx+8]
    mov rcx, r13
    mov edx, r14d
    call FindBinding
    test rax, rax
    jz defult_not_found
    movsx r8d, word [rbx+8]  ; signed X from data bits 0-15
    movsx r9d, word [rbx+10] ; signed Y from data bits 16-31
    mov rcx, [rax+8]
    mov edx, r8d
    mov r8d, r9d
    call BroadcastMouseFunc
    mov eax, 1
    jmp defult_done

k_WindowClose:
    mov r14d, 16
    jmp k_Window
k_WindowSize:
    mov r14d, 17            ; data = wParam
    jmp k_Window
k_WindowEnterResize:
    mov r14d, 20
    jmp k_Window
k_WindowExitResize:
    mov r14d, 21
    jmp k_Window
k_WindowResize:
    mov r14d, 22            ; WM_SIZING: data = copied RECT* from lParam
k_Window:
    lea r13, [r12+32]       ; Window table
    mov r15, [rbx+8]
    mov rcx, r13
    mov edx, r14d
    call FindBinding
    test rax, rax
    jz defult_not_found
    mov rcx, [rax+8]        ; FWindowFUNC*
    mov rdx, r15
    call BroadcastWindowFunc
    mov eax, 1
    jmp defult_done

defult_not_found:
    xor eax, eax
defult_done:
    add rsp, 32
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

defult_return_zero:
    xor eax, eax
    ret

iboxImpl:
    ; inputs
    ; rcx = adr boundres RECT (left, top, right, bottom) x and y
    ; rdx = type

    push rcx
    push rdx

    sub rsp, 48
    call GetProcessHeap

    mov rcx, rax
    mov rdx, 8
    mov r8, [adrbox]
    movzx r9, word [r8]
    add r9, 17
    mov [r8], r9w
    mov [rsp+40], r9
    call HeapReAlloc
    mov [adrbox], rax
    mov r8, [rsp+40]

    add rsp, 48

    pop rdx
    pop rcx

    mov byte [rax+r8-1], dl

    mov r9, [rcx]
    sub r8, 17
    mov [rax+r8], r9 
    
    mov r9, [rcx+8]
    mov [rax+r8+8], r9

    ret

WindowResizedCallbackImpl:
    ; rcx input adr
    mov [sizechange], rcx
    ret

init:
    ; functions
    ; rcx
    ; rdx
    ; r8
    ; r9
    ; stack
    push r10
    sub rsp, 40

    mov rcx, 8200 ; size 1025*8 max 1024
    xor rdx, rdx
    call NwxAlocateHeap
    mov [idtable], rax
    push rax
    mov rcx, 16
    xor rdx, rdx
    call NwxAlocateHeap
    mov [rect], rax
    mov rcx, 2
    xor rdx, rdx
    call NwxAlocateHeap
    mov [adrbox], rax

%if 0
    call GetProcessHeap
    push rax
    mov rcx, rax 
    mov rdx, 8 ; flaga
    mov r8, 8200
    call HeapAlloc
    mov [idtable], rax
    push rax
    mov rcx, [rsp+8]
    ; mov rcx, rcx
    mov rdx, 8
    mov r8, 16
    call HeapAlloc
    mov [rect], rax
    pop rax
    pop rcx
    push rax
    ; mov rcx, rcx
    mov rdx, 8
    mov r8, 2
    call HeapAlloc
    mov [adrbox], rax

%endif

    mov word [rax], 2
    pop rax

    add rsp, 40

    ; last 1024
    lea rdx, [s_NULL]
    mov [rax], rdx
    lea rdx, [s_CREATE] 
    mov [rax + 1*8], rdx
    lea rdx, [s_DESTROY]
    mov [rax + 2*8], rdx
    mov r10, 2
    lea rdx, [s_Windows]
.setdefultwin:
    inc r10
    cmp r10, 1024
    jge .setdefultwin_end
    mov [rax + r10 * 8], rdx
    jmp .setdefultwin

.setdefultwin_end:
    lea rdx, [s_SIZE]
    mov [rax + 5*8], rdx
    lea rdx, [s_Close]
    mov [rax + 16*8], rdx
    lea rdx, [s_NCCALCSIZE]
    mov [rax + 131*8], rdx
    lea rdx, [s_NCHITTEST]
    mov [rax + 132*8], rdx
    ; inputs
    lea rdx, [s_KEYDOWN]
    mov [rax + 256*8], rdx
    lea rdx, [s_KEYUP]
    mov [rax + 257*8], rdx
    lea rdx, [s_SYSKEYDOWN]
    mov [rax + 260*8], rdx
    lea rdx, [s_SYSKEYUP]
    mov [rax + 261*8], rdx
    ; inputs mouse
    lea rdx, [s_LBUTTONDOWN]
    mov [rax + 513*8], rdx
    lea rdx, [s_LBUTTONUP]
    mov [rax + 514*8], rdx
    lea rdx, [s_RBUTTONDOWN]
    mov [rax + 516*8], rdx
    lea rdx, [s_RBUTTONUP]
    mov [rax + 517*8], rdx
    lea rdx, [s_MBUTTONDOWN]
    mov [rax + 519*8], rdx
    lea rdx, [s_MBUTTONUP]
    mov [rax + 520*8], rdx
    lea rdx, [s_MOUSEMOVE]
    mov [rax + 512*8], rdx
    lea rdx, [s_XBUTTONDOWN]
    mov [rax + 523*8], rdx
    lea rdx, [s_XBUTTONUP]
    mov [rax + 524*8], rdx
    ;end
    lea rdx, [s_ENTERSIZEMOVE]
    mov [rax + 561*8], rdx
    lea rdx, [s_EXITSIZEMOVE]
    mov [rax + 562*8], rdx
    lea rdx, [s_SIZING]
    mov [rax + 532*8], rdx

    pop r10
    ret

destroy:
    sub rsp, 40

    call GetProcessHeap

    push rax
    mov rcx, rax                  
    mov rdx, 0 ; flaga
    mov r8, [idtable]     
    call HeapFree
    pop rcx
    ; mov rcx, rcx
    mov rdx, 0
    mov r8, [rect]
    call HeapFree

    add rsp, 40
    ret

write:
    sub rsp, 64

    ; 1. Zapisujemy Twoje argumenty bezpośrednio do schowka na stosie
    mov [rsp + 48], rcx        
    mov [rsp + 56], rdx        

    ; 2. Pobieramy uchwyt standardowego wyjścia
    mov rcx, -11        
    call GetStdHandle          ; Wynik wraca w RAX

    ; 3. Przywracamy Twoje argumenty ze schowka prosto do rejestrów WriteFile
    mov rcx, rax               ; 1. arg: uchwyt z RAX
    mov rdx, [rsp + 48]        ; 2. arg: przywrócony wskaźnik na tekst
    mov r8,  [rsp + 56]        ; 3. arg: przywrócona długość tekstu
    lea r9,  [rsp + 40]        ; 4. arg: adres na zmienną bytes_written
    mov qword [rsp + 32], 0    ; 5. arg: lpOverlapped = NULL

    call WriteFile

    ; Sprzątamy stos i wracamy
    add rsp, 64
    ret

print_decimal:
    ; Wejście: RCX = liczba do wypisania (unsigned 64-bit)
    push rdi
    push rbp
    mov rbp, rsp

    ;push rax
    ;push r9
    ;push r8
    ;push rcx
    ;push rdx
    ;push "a: "
    ;movzx rcx, word [r10+14]
    ;mov rdx, rsp
    ;mov r8, 3
    ;call print_decimal
    ;pop rax
    ;pop rdx
    ;pop rcx
    ;pop r8
    ;pop r9
    ;pop rax

    ; kom if decimal is not working do kom like ";"
    ;push rcx
    ;mov rcx, rdx
    ;mov rdx, 2
    ;call write
    ;pop rcx
    ; end
    
    ; Zachowujemy rejestry, które zgodnie z Windows ABI musimy przywrócić przed wyjściem
    push rbx
    push r12
    push rcx

    mov rcx, rdx
    mov rdx, r8
    call write

    pop rcx
    
    ; Rezerwujemy przestrzeń na stosie:
    ; - 24 bajty na bufor tekstowy (max 20 cyfr + '\n' + dopełnienie)
    ; - 32 bajty na shadow space dla funkcji 'write'
    ; Razem: 56 bajtów. Stos pozostanie wyrównany do 16 bajtów.
    sub rsp, 56
    
    ; Przygotowujemy wskaźnik końca bufora tekstowego (bufor zaczyna się powyżej shadow space)
    ; Shadow space zajmuje [rsp] do [rsp+31], więc nasz bezpieczny bufor tekstowy umieścimy wyżej.
    lea rdi, [rsp + 55]         ; RDI wskazuje na koniec zarezerwowanej przestrzeni bufora
    mov byte [rdi], 10          ; Wstawiamy znak nowej linii '\n' (ASCII 10)
    
    mov rax, rcx                ; Przenosimy liczbę z RCX do RAX dla instrukcji 'div'
    mov rbx, 10                 ; RBX = dzielnik (baza 10)
    mov r12, 1                  ; R12 = licznik długości tekstu (zaczynamy od 1, bo mamy już '\n')

.conversion_loop:
    xor rdx, rdx                ; Zerujemy RDX przed dzieleniem (bardzo ważne!)
    div rbx                     ; Dzielimy RDX:RAX przez 10. Wynik w RAX, reszta (cyfra) w RDX
    
    add dl, '0'                 ; Zamieniamy cyfrę (0-9) na znak ASCII
    dec rdi                     ; Przesuwamy wskaźnik bufora o 1 bajt w lewo (w stronę niższych adresów)
    mov [rdi], dl               ; Zapisujemy znak do bufora
    inc r12                     ; Zwiększamy długość tekstu
    
    test rax, rax               ; Czy iloraz wynosi 0?
    jnz .conversion_loop        ; Jeśli nie, pętla kręci się dalej

    ; Przygotowanie argumentów do Twojej funkcji write(rcx=bufor, rdx=długość)
    mov rcx, rdi                ; RCX = adres początku tekstu w buforze na stosie
    mov rdx, r12                ; RDX = obliczona długość tekstu
    
    call write                  ; Wywołujemy Twoją funkcję wypisującą

    ; Sprzątanie stosu i odtworzenie rejestrów (dokładnie w odwrotnej kolejności!)
    add rsp, 56
    pop r12
    pop rbx
    pop rbp
    pop rdi
    ret

WindowProc:
    push r10
    
; =========================================================================
; Parametry wejściowe (zgodnie z Windows x64 ABI):
; RCX = hWnd (Uchwyt okna - bierzemy go stąd!)
; RDX = uMsg (np. WM_MOUSEMOVE)
; R8  = wParam (keys on keyboard)
; R9  = lParam (Pozycja myszy: dolne 16-bit to X, górne 16-bit to Y)
; =========================================================================

    cmp edx, 1024
    ja s_Windows

    mov eax, edx
    mov r10, [rel idtable]

    jmp [r10 + rax * 8]

s_Windows:
    sub rsp, 32
    call DefWindowProcW
    add rsp, 32
    pop r10
    ret
s_NULL: ; id 0x0000 = 0
    mov rax, 0
    pop r10
    ret
s_CREATE: ; id 0x0001 = 1
    mov rax, 0
    pop r10
    ret
s_DESTROY: ; id 0x0002 = 2
    sub rsp, 32
    mov ecx, 0
    call PostQuitMessage
    add rsp, 32
    mov rax, 0
    pop r10
    ret
s_SIZE: ; id 0x0005 = 5
    cmp r8d, 1
    je .minimalizedsreen
    cmp r8d, 0
    je .restored
    cmp r8d, 2
    je .maxed
    jmp s_Windows

.minimalizedsreen:
    mov byte [rel minimalized], 1
    jmp .queue
.restored:
    mov byte [rel minimalized], 0
    jmp .queue
.maxed:
    mov byte [rel minimalized], 0
.queue:
    ; PushWindowEvent(type = WindowSize, data = wParam)
    mov rdx, r8
    mov ecx, 17
    sub rsp, 32
    call PushWindowEvent
    add rsp, 32
    xor eax, eax
    pop r10
    ret
s_Close: ; id 0x0010 = 16
    ; windowshuldclose is the variable itself, not a pointer stored in it.
    mov byte [rel windowshuldclose], 1
    mov ecx, 16             ; WindowClose
    xor edx, edx
    sub rsp, 32
    call PushWindowEvent
    add rsp, 32
    xor eax, eax
    pop r10
    ret
s_NCCALCSIZE: ; id 0x0083 = 131
    xor eax, eax
    pop r10
    ret
s_NCHITTEST: ; id 0x0084 = 132
    push r10
    push rsi
    push rdi

    mov r10, r9
    movzx rsi, r10w ; rsi = x
    shr r10, 16
    movzx rdi, r10w ; rdi = y

    sub rsp, 40
    mov rdx, [rect]
    call GetWindowRect
    ; od lewej sciany do dołu i z zgodnie z kierunkiem zegara
    add rsp, 40
    mov rdx, [rect]

    sub rsp, 16
    movzx ecx, byte [rel boundssize]
    movsxd rax, dword [rdx] ; left
    add rax, rcx
    mov dword [rsp], eax
    movsxd rax, dword [rdx+8] ; right
    sub rax, rcx
    mov dword [rsp+8], eax
    inc rcx
    shr rcx, 1
    movsxd rax, dword [rdx+4] ; top
    add rax, rcx
    mov dword [rsp+4], eax
    movsxd rax, dword [rdx+12] ; bottom
    sub rax, rcx

    cmp rdi, rax ; bottom
    jge .chek_bottom
    cmp edi, dword [rsp+4] ; top
    jle .chek_top
    cmp esi, dword [rsp+8] ; right
    jge .exit_11
    cmp esi, dword [rsp] ; left
    jle .exit_10

; somting
    ; 20 HTCLOSE, 9 HTMAXBUTTON, 8 HTMINBUTTON, 2 HTCAPTION
    ; Close window, full screen, minimalized window, move window
    ; registers free: r10, rax, rdx???, r9???
    ; registers full: RCX = hWnd, 
    movzx rax, dword [rdx]
    sub si, ax
    movzx rax, dword [rdx+4]
    sub di, ax

    mov r10, [adrbox]
    movzx rax, word [r10]
    push rcx
    sub rax, 2
    mov rcx, 17
    xor rdx, rdx
    div rcx
    mov rdx, rax
    xor rax, rax
    sub r10, 15
    xor rcx, rcx
.loop2:
    cmp rax, rdx
    jge .loop2end
    inc rax
    add r10, 17
    cmp di, word [r10 + 14] ; bootom
    jg .loop2
    cmp si, word [r10] ; left
    jl .loop2
    cmp si, word [r10+8] ; right
    jg .loop2
    cmp di, word [r10+6] ; top
    jl .loop2
    movzx rax, byte [r10 + 16] ; type
    ;push 'a'
    ;mov rcx, rsp
    ;mov rdx, 1
    ;call write
    ;pop rax
    cmp rax, 2
    mov rcx, 2
    je .loop2
    pop rcx
    jmp .exit
.loop2end:
    cmp rcx, 0
    je .end2
    mov rax, rcx
    pop rcx
    jmp .exit

.end2:
    pop rcx
;end

    mov rax, 1
    jmp .exit

.chek_top:
    cmp esi, dword [rsp+8]
    jge .exit_14
    cmp esi, dword [rsp]
    jle .exit_13
    jmp .exit_12
.chek_bottom:
    cmp esi, dword [rsp]
    jle .exit_16
    cmp esi, dword [rsp+8]
    jge .exit_17
    jmp .exit_15

.exit_10:
    mov rax, 10
    jmp .exit
.exit_11:
    mov rax, 11
    jmp .exit
.exit_12:
    mov rax, 12
    jmp .exit
.exit_13:
    mov rax, 13
    jmp .exit
.exit_14:
    mov rax, 14
    jmp .exit
.exit_15:
    mov rax, 15
    jmp .exit
.exit_16:
    mov rax, 16
    jmp .exit
.exit_17:
    mov rax, 17
    jmp .exit
.out_window:
    mov rax, 0 ; otside
.exit:
    add rsp, 16
    pop rdi
    pop rsi
    pop r10
    pop r10

    ret

s_ENTERSIZEMOVE: ; id 0x0231 = 561
    mov rax, [rel sizechange]
    test rax, rax
    jz .no_callback
    mov byte [rax], 1
.no_callback:
    mov ecx, 20             ; WindowEnterResize
    xor edx, edx
    sub rsp, 32
    call PushWindowEvent
    add rsp, 32
    xor eax, eax
    pop r10
    ret

s_EXITSIZEMOVE: ; id 0x0232 = 562
    mov rax, [rel sizechange]
    test rax, rax
    jz .no_callback
    mov byte [rax], 0
.no_callback:
    mov ecx, 21             ; WindowExitResize
    xor edx, edx
    sub rsp, 32
    call PushWindowEvent
    add rsp, 32
    xor eax, eax
    pop r10
    ret

s_SIZING: ; id 0x0214 = 532
    ; WM_SIZING: C++ copies the temporary lParam (RECT*) before queueing.
    mov rcx, 22             ; WindowResize
    mov rdx, r9
    sub rsp, 32
    call PushWindowEvent
    add rsp, 32
    mov eax, 1              ; WM_SIZING was processed
    pop r10
    ret

QueueKeyboardEvent:
    ; r8 = virtual key, r9 = KEY/KEY_UP, r10 = additional ALT flag.
    ; PushInputEvent collects the current modifiers in C++.
    or r9d, r10d
    mov eax, r9d
    test eax, 128
    jz .down
    mov ecx, 2              ; KeyBoardUP
    jmp .ready
.down:
    mov ecx, 1              ; KeyBoardDOWN
.ready:
    mov rdx, r9
    sub rsp, 40             ; align the outgoing Win64 call
    call PushInputEvent
    add rsp, 40
    ret

s_KEYDOWN: ; id 0x0100 = 256
    mov r9d, 1
    xor r10d, r10d
    call QueueKeyboardEvent
    jmp InputEventDone

s_KEYUP: ; id 0x0101 = 257
    mov r9d, 128
    xor r10d, r10d
    call QueueKeyboardEvent
    jmp InputEventDone

s_SYSKEYDOWN: ; id 0x0104 = 260
    mov r9d, 1
    mov r10d, 8
    call QueueKeyboardEvent
    jmp InputEventDone

s_SYSKEYUP: ; id 0x0105 = 261
    mov r9d, 128
    mov r10d, 8
    call QueueKeyboardEvent
    jmp InputEventDone

; QueueMouseEvent: r8d = button, r9 = lParam, r10d = event type,
; r11d = KEY/KEY_UP. It packs data for DefultEvent and queues it.
QueueMouseEvent:
    mov eax, r8d            ; preserve button in ax
    mov r8d, r9d
    shl r8, 16              ; X -> bits 16-31, Y -> bits 32-47
    mov r8w, ax             ; button -> bits 0-15
    mov rcx, r10
    mov rdx, r11
    sub rsp, 40
    call PushInputEvent
    add rsp, 40
    ret

s_LBUTTONDOWN: ; id 0x0201 = 513
    mov r8d, 1
    mov r10d, 3
    mov r11d, 1
    call QueueMouseEvent
    jmp InputEventDone

s_LBUTTONUP: ; id 0x0202 = 514
    mov r8d, 1
    mov r10d, 4
    mov r11d, 128
    call QueueMouseEvent
    jmp InputEventDone

s_RBUTTONDOWN: ; id 0x0204 = 516
    mov r8d, 2
    mov r10d, 3
    mov r11d, 1
    call QueueMouseEvent
    jmp InputEventDone

s_RBUTTONUP: ; id 0x0205 = 517
    mov r8d, 2
    mov r10d, 4
    mov r11d, 128
    call QueueMouseEvent
    jmp InputEventDone

s_MBUTTONDOWN: ; id 0x0207 = 519
    mov r8d, 4
    mov r10d, 3
    mov r11d, 1
    call QueueMouseEvent
    jmp InputEventDone

s_MBUTTONUP: ; id 0x0208 = 520
    mov r8d, 4
    mov r10d, 4
    mov r11d, 128
    call QueueMouseEvent
    jmp InputEventDone

s_MOUSEMOVE: ; id 0x0200 = 512
    ; MouseMove data: X bits 0-15, Y bits 16-31.
    mov r8d, r9d
    mov ecx, 5
    xor edx, edx
    sub rsp, 32
    call PushInputEvent
    add rsp, 32
    jmp InputEventDone

s_XBUTTONDOWN: ; id 0x020B = 523
    shr r8d, 16
    cmp r8d, 1
    je .xbutton1_down
    cmp r8d, 2
    jne InputEventDone
    mov r8d, 6
    jmp .ready_down
.xbutton1_down:
    mov r8d, 5
.ready_down:
    mov r10d, 3
    mov r11d, 1
    call QueueMouseEvent
    jmp InputEventDone

s_XBUTTONUP: ; id 0x020C = 524
    shr r8d, 16
    cmp r8d, 1
    je .xbutton1_up
    cmp r8d, 2
    jne InputEventDone
    mov r8d, 6
    jmp .ready_up
.xbutton1_up:
    mov r8d, 5
.ready_up:
    mov r10d, 4
    mov r11d, 128
    call QueueMouseEvent
    jmp InputEventDone

InputEventDone:
    xor eax, eax
    pop r10
    ret
