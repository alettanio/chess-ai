bits 64
default rel

extern GetProcessHeap, HeapFree, GetWindowRect, PostQuitMessage, DefWindowProcW, GetMessageTime
extern GetStdHandle, WriteFile, GetKeyboardState
extern PushInput
extern windowshuldclose, boundssize
extern NwxAlocateHeap, NwxFreeHeap, NwxReAllocHeap
extern Events
extern EventBindings
extern UiHitTree, DispatchUiHit
extern BroadcastFunc, BroadcastMouseFunc, BroadcastWindowFunc, GetKeyState

section .drectve
    db "-export:DefultEvent -export:TranslateEvent -export:HitTestUiTree", 0

section .data
idtable dq 0
rect dq 0
adrbox dq 0
types dq 0
modstate dd 0                       ; InputFlags: SHIFT=2 CONTROL=4 ALT=8 CAPSLOCK=16
minWidth dd 0
minHeight dd 0

section .text
global WindowProc
global init
global destroy
global TranslateEvent
global DefultEvent
global HitTestUiTree
global iboxImpl
global iboxClearImpl
global setMinWindowSizeImpl

; FindBinding — liniowe przeszukiwanie tablicy TBindingTable (od końca do 0)
; rdx = TBindingTable* (TArray<Entry>: Data +0, ArrayNum +8; Entry = 16 B)
; r8d = 32-bitowy klucz zdarzenia; zwraca rax = DelegateType* lub 0.
FindBinding:
    mov r10, [rdx]
    movsxd r11, dword [rdx+8]       ; movsxd = rozszerzenie znaku 32-bit -> 64-bit
    test r10, r10
    jz .notfound
.loop:
    dec r11
    js .notfound                    ; js = skok gdy wynik ujemny (r11 < 0)
    mov r9, r11
    shl r9, 4                       ; shl 4 = mnożenie indeksu przez 16 (sizeof Entry)
    cmp dword [r10+r9], r8d
    jne .loop
    mov rax, [r10+r9+8]
    ret
.notfound:
    xor eax, eax
    ret

; =============================================================================
; HitTestUiTree — hierarchiczny hit-test UI z podziałem okna na 4 ćwiartki
; Wejście (Win64 ABI): ecx = X kursora, edx = Y kursora, r8b = wymagana flaga
;   (EUiHitFlags: 2 = LeftClick, 4 = RightClick, 8 = Hover)
; Wyjście: rax = FUiHitNode* o najwyższym ZOrder lub 0 gdy brak trafienia.
; =============================================================================
HitTestUiTree:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 72                     ; lokalny stos DFS (32 x int16_t = 64 B + wyrównanie)

    lea r10, [rel UiHitTree]
    mov r11, [r10]                  ; r11 = UiHitTree.Nodes
    test r11, r11
    jz .ret_null
    mov eax, dword [r10 + 8]        ; UiHitTree.NodeCount
    test eax, eax
    jz .ret_null
    movsx r12d, word [r10 + 16]     ; movsx = rozszerzenie znaku 16-bit -> 32-bit (RootHead)
    test r12d, r12d
    js .ret_null

    ; --- Krok 1: bezgałęziowe wyznaczenie bitu ćwiartki okna (1, 2, 4 lub 8) ---
    xor eax, eax
    cmp cx, word [r10 + 12]         ; X >= HalfWidth? (prawa połowa)
    setge al                        ; setge = ustawia 1 gdy >= (signed), inaczej 0
    xor r9d, r9d
    cmp dx, word [r10 + 14]         ; Y >= HalfHeight? (dolna połowa)
    setge r9b
    shl r9b, 1                      ; bit 1 = dolna połowa (0 lub 2)
    or al, r9b                      ; al = numer ćwiartki 0..3 (TL=0, TR=1, BL=2, BR=3)
    mov ebx, ecx                    ; bx = X kursora (zwalniamy cl pod przesunięcie bitowe)
    mov cl, al
    mov r9d, 1
    shl r9d, cl                     ; r9b = maska 1-bitowa ćwiartki (1, 2, 4 lub 8)

    xor r13, r13                    ; r13 = najlepsze trafienie (FUiHitNode* lub 0)
    xor r14d, r14d                  ; r14d = najwyższy ZOrder trafionego widgetu
    xor edi, edi                    ; edi = wskaźnik szczytu lokalnego stosu DFS
    mov word [rsp], r12w            ; wrzucamy RootHead na stos
    inc edi

    ; --- Krok 2: iteracyjny DFS Parent -> Child z odrzucaniem po ćwiartce i AABB ---
.dfs_loop:
    test edi, edi
    jz .dfs_done
    dec edi
    movsx rax, word [rsp + rdi*2]   ; pobieramy indeks węzła ze stosu DFS
    cmp eax, dword [r10 + 8]        ; zabezpieczenie przed indeksem poza NodeCount
    jae .dfs_loop                   ; jae = skok gdy >= (unsigned)
    shl rax, 5                      ; shl 5 = mnożenie przez 32 (sizeof FUiHitNode)
    lea rsi, [r11 + rax]            ; rsi = &Nodes[idx]

    ; Najpierw odkładamy NextSibling na stos, aby odwiedzić rodzeństwo po tym poddrzewie
    movsx ecx, word [rsi + 14]      ; NextSibling (+14)
    test ecx, ecx
    js .no_sibling
    cmp edi, 32
    jge .no_sibling
    mov word [rsp + rdi*2], cx
    inc edi
.no_sibling:
    ; Szybkie odrzucenie całego panelu i jego dzieci 1 instrukcją po masce ćwiartki:
    test byte [rsi + 8], r9b        ; test = logiczne AND bez zapisu (QuadMask & bit ćwiartki)
    jz .dfs_loop
    test byte [rsi + 10], 1         ; bit 0 w Flags = Enabled
    jz .dfs_loop

    ; Sprawdzenie prostokąta AABB węzła (Left +0, Top +2, Right +4, Bottom +6)
    cmp bx, word [rsi + 0]
    jl .dfs_loop
    cmp bx, word [rsi + 4]
    jg .dfs_loop
    cmp dx, word [rsi + 2]
    jl .dfs_loop
    cmp dx, word [rsi + 6]
    jg .dfs_loop

    ; Węzeł trafiony: jeśli to interaktywny widget (Kind == 1), sprawdzamy flagę i ZOrder
    cmp byte [rsi + 9], 1
    jne .descend_children
    test byte [rsi + 10], r8b       ; czy obsługuje ten typ zdarzenia (LPM/PPM/Hover)?
    jz .descend_children
    test r13, r13
    jz .take_best
    cmp dword [rsi + 24], r14d      ; ZOrder (+24): >= wygrywa (dziecko nad rodzicem)
    jb .descend_children
.take_best:
    mov r13, rsi
    mov r14d, dword [rsi + 24]

.descend_children:
    ; Schodzimy w głąb hierarchii (Panel -> podpanele -> przyciski) przez FirstChild (+12)
    movsx ecx, word [rsi + 12]
    test ecx, ecx
    js .dfs_loop
    cmp edi, 32
    jge .dfs_loop
    mov word [rsp + rdi*2], cx
    inc edi
    jmp .dfs_loop

.dfs_done:
    mov rax, r13
    add rsp, 72
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

.ret_null:
    xor eax, eax
    add rsp, 72
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

TranslateEvent:
    ; inputs
    ; rcx = adr Eventpointer&
    movzx rax, byte [rcx]

DefultEvent:                        ; rcx = Eventpointer*
    test rcx, rcx
    jz k_None
    movzx eax, byte [rcx]
    cmp eax, 22
    ja k_None
    lea rdx, [EventBindings]
    mov r10, [types]
    test r10, r10
    jz k_None
    jmp [r10 + rax*8]

k_KeyboardDown:
    mov r8d, 0x01                   ; KEY
    movzx eax, byte [rcx+8]
    lea r9d, [rax-0x10]
    cmp r9d, 2                      ; Shift, Ctrl or Alt?
    ja k_Key
    lea r9d, [rax-0x0F]
    bts dword [modstate], r9d       ; bts = Bit Test and Set (ustawia bit modyfikatora na 1)
    jmp k_Key
k_KeyboardUP:
    mov r8d, 0x80                   ; KEY_UP
    movzx eax, byte [rcx+8]
    cmp eax, 0x14                   ; Caps Lock: toggle once per press
    jne .mods
    xor dword [modstate], 0x10
    jmp k_Key
.mods:
    lea r9d, [rax-0x10]
    cmp r9d, 2
    ja k_Key
    lea r9d, [rax-0x0F]
    btr dword [modstate], r9d       ; btr = Bit Test and Reset (zeruje bit modyfikatora na 0)
k_Key:
    or r8d, [modstate]
    shl r8d, 8
    mov r8b, al                     ; key = flags:vk
    call FindBinding
    test rax, rax
    jnz .hit
    btr r8d, 12                     ; btr 12 = usuwa bit CAPSLOCK i ponawia szukanie
    jnc k_None
    call FindBinding
    test rax, rax
    jz k_None
.hit:
    mov rcx, rax
    sub rsp, 40
    call BroadcastFunc
    jmp k_Done

k_MouseDOWN:
    mov r8d, 3 << 16
    jmp k_Button
k_MouseUP:
    mov r8d, 4 << 16
k_Button:
    ; Jeśli aktywne jest drzewo UI (UiHitTree.NodeCount > 0), kierujemy LPM/PPM przez HitTestUiTree
    cmp dword [rel UiHitTree + 8], 0
    je .btn_fallback
    movzx r9d, word [rcx+8]         ; numer przycisku myszy (1=LPM, 2=PPM)
    cmp r9d, 1
    je .btn_ui_left
    cmp r9d, 2
    jne .btn_fallback               ; ŚPM/XButton pomija UI i idzie do EventBindings
    mov r10d, 4                     ; EUiHitFlags::RightClick
    jmp .btn_ui_dispatch
.btn_ui_left:
    mov r10d, 2                     ; EUiHitFlags::LeftClick
.btn_ui_dispatch:
    push rbx
    push r12
    push r13
    sub rsp, 48                     ; shadow space (32 B) + 5. argument Y na [rsp+32]
    mov rbx, rcx                    ; rbx = Eventpointer*
    mov r12d, eax                   ; r12d = eventType (3 lub 4)
    mov r13d, r9d                   ; r13d = button
    movsx ecx, word [rbx+10]        ; X
    movsx edx, word [rbx+12]        ; Y
    mov r8b, r10b                   ; wymagana flaga UI
    call HitTestUiTree
    test rax, rax
    jz .btn_ui_not_consumed
    mov rcx, rax                    ; 1. arg: FUiHitNode*
    mov edx, r12d                   ; 2. arg: eventType
    mov r8d, r13d                   ; 3. arg: button
    movsx r9d, word [rbx+10]        ; 4. arg: X
    movsx eax, word [rbx+12]
    mov dword [rsp+32], eax         ; 5. arg na stosie: Y
    call DispatchUiHit
    test eax, eax                   ; 1 = UI skonsumowało kliknięcie
    jz .btn_ui_not_consumed
    add rsp, 48
    pop r13
    pop r12
    pop rbx
    mov eax, 1
    ret
.btn_ui_not_consumed:
    mov rcx, rbx
    mov eax, r12d
    add rsp, 48
    pop r13
    pop r12
    pop rbx
    lea rdx, [EventBindings]
    mov r8d, eax
    shl r8d, 16
.btn_fallback:
    mov r8w, [rcx+8]                ; button
    add rdx, 16                     ; Mouse table
    call FindBinding
    test rax, rax
    jz k_None
    movsx edx, word [rcx+10]        ; X
    movsx r8d, word [rcx+12]        ; Y
    jmp k_CallMouse

k_MouseMove:
    ; Aktualizacja hover w drzewie UI (nie blokuje normalnych callbacków MouseMove)
    cmp dword [rel UiHitTree + 8], 0
    je .move_bindings
    push rbx
    push r12
    push r13
    sub rsp, 48
    mov rbx, rcx
    movsx ecx, word [rbx+8]         ; X
    movsx edx, word [rbx+10]        ; Y
    mov r8b, 8                      ; EUiHitFlags::Hover
    call HitTestUiTree
    mov rcx, rax                    ; trafiony widget lub 0 (dla Unhover)
    mov edx, 5                      ; MouseMove
    xor r8d, r8d                    ; button = 0
    movsx r9d, word [rbx+8]         ; X
    movsx eax, word [rbx+10]
    mov dword [rsp+32], eax         ; Y
    call DispatchUiHit
    mov rcx, rbx
    add rsp, 48
    pop r13
    pop r12
    pop rbx
    lea rdx, [EventBindings]
.move_bindings:
    mov r8d, 5 << 16
    add rdx, 16
    call FindBinding
    test rax, rax
    jz k_None
    movsx edx, word [rcx+8]
    movsx r8d, word [rcx+10]
k_CallMouse:
    mov rcx, rax
    sub rsp, 40
    call BroadcastMouseFunc
    jmp k_Done

k_MouseWheel:
    mov r8d, 6 << 16
    add rdx, 16
    call FindBinding
    test rax, rax
    jz k_None
    movsx edx, word [rcx+8]         ; wheel delta (signed, +/-120 per notch)
    movsx r8d, word [rcx+10]        ; screen X (optional)
    jmp k_CallMouse

k_WindowClose:                      ; all window events share one body
k_WindowSize:
k_WindowEnterResize:
k_WindowExitResize:
k_WindowResize:
    mov r8d, eax                    ; key = event type
    add rdx, 32                     ; Window table
    call FindBinding
    test rax, rax
    jz k_None
    mov rdx, [rcx+8]                ; data
    mov rcx, rax
    sub rsp, 40
    call BroadcastWindowFunc
k_Done:
    add rsp, 40
    mov eax, 1
    ret
k_None:
    xor eax, eax
    ret

iboxImpl:
    ; inputs
    ; rcx = adr boundres RECT (left, top, right, bottom) x and y
    ; rdx = type

    push rcx
    push rdx

    sub rsp, 56                     ; 56 keeps rsp 16-byte aligned for the call

    mov rcx, [adrbox]
    movzx rdx, word [rcx]
    add rdx, 17
    mov [rcx], dx
    mov [rsp+40], rdx
    call NwxReAllocHeap
    mov [adrbox], rax
    mov r8, [rsp+40]

%if 0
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
%endif

    add rsp, 56

    pop rdx
    pop rcx

    mov byte [rax+r8-1], dl

    mov r9, [rcx]
    sub r8, 17
    mov [rax+r8], r9 
    
    mov r9, [rcx+8]
    mov [rax+r8+8], r9

    ret

iboxClearImpl:
    mov rax, [adrbox]
    test rax, rax
    jz .done
    mov word [rax], 2
.done:
    ret

setMinWindowSizeImpl:
    ; rcx = minWidth, rdx = minHeight
    mov dword [minWidth], ecx
    mov dword [minHeight], edx
    ret

init:
    ; functions
    ; rcx
    ; rdx
    ; r8
    ; r9
    ; stack
    push r10
    sub rsp, 32                     ; push + 32 keeps rsp 16-byte aligned

    mov rcx, 8200 ; size 1025*8 max 1024
    xor rdx, rdx
    call NwxAlocateHeap
    mov [idtable], rax
    mov rcx, 16
    xor rdx, rdx
    call NwxAlocateHeap
    mov [rect], rax
    mov rcx, 256 ; Every Type
    xor rdx, rdx
    call NwxAlocateHeap
    mov [types], rax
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

    mov rcx, 256 ; Every Type
    xor rdx, rdx
    call NwxAlocateHeap
    mov [types], rax

%endif

    mov word [rax], 2
    mov rax, [idtable]

    add rsp, 32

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
    cmp r10, 1025                   ; include entry 1024 (WM_USER)
    jge .setdefultwin_end
    mov [rax + r10 * 8], rdx
    jmp .setdefultwin

.setdefultwin_end:
    lea rdx, [s_SIZE]
    mov [rax + 5*8], rdx
    lea rdx, [s_SETFOCUS]
    mov [rax + 7*8], rdx
    lea rdx, [s_KILLFOCUS]
    mov [rax + 8*8], rdx
    lea rdx, [s_Close]
    mov [rax + 16*8], rdx
    lea rdx, [s_GETMINMAXINFO]
    mov [rax + 36*8], rdx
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
    ; mouse move:
    lea rdx, [s_MOUSEMOVE]
    mov [rax + 512*8], rdx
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
    lea rdx, [s_MOUSEWHEEL]
    mov [rax + 522*8], rdx
    lea rdx, [s_XBUTTONDOWN]
    mov [rax + 523*8], rdx
    lea rdx, [s_XBUTTONUP]
    mov [rax + 524*8], rdx
    ;end
    lea rdx, [s_SIZING]
    mov [rax + 532*8], rdx
    lea rdx, [s_ENTERSIZEMOVE]
    mov [rax + 561*8], rdx
    lea rdx, [s_EXITSIZEMOVE]
    mov [rax + 562*8], rdx

    ; types
    mov rax, [types]

    lea rdx, [k_None]           
    mov ecx, 22
.filltypes:
    mov [rax + rcx*8], rdx
    dec ecx
    jns .filltypes

    lea rdx, [k_KeyboardDown]
    mov [rax + 1*8], rdx
    lea rdx, [k_KeyboardUP]
    mov [rax + 2*8], rdx
    lea rdx, [k_MouseDOWN]
    mov [rax + 3*8], rdx
    lea rdx, [k_MouseUP]
    mov [rax + 4*8], rdx
    lea rdx, [k_MouseMove]
    mov [rax + 5*8], rdx
    lea rdx, [k_MouseWheel]
    mov [rax + 6*8], rdx
    lea rdx, [k_WindowClose]
    mov [rax + 16*8], rdx
    lea rdx, [k_WindowSize]
    mov [rax + 17*8], rdx
    lea rdx, [k_WindowEnterResize]
    mov [rax + 20*8], rdx
    lea rdx, [k_WindowExitResize]
    mov [rax + 21*8], rdx
    lea rdx, [k_WindowResize]
    mov [rax + 22*8], rdx


    pop r10
    ret

destroy:
    sub rsp, 40

    call GetProcessHeap

    mov [rsp+32], rax               ; heap handle (no push: keeps alignment)
    mov rcx, rax                  
    mov rdx, 0 ; flaga
    mov r8, [idtable]     
    call HeapFree
    mov rcx, [rsp+32]
    mov rdx, 0
    mov r8, [rect]
    call HeapFree
    mov rcx, [rsp+32]
    mov rdx, 0
    mov r8, [adrbox]
    call HeapFree
    mov rcx, [rsp+32]
    mov rdx, 0
    mov r8, [types]
    call HeapFree
    xor eax, eax
    mov [idtable], rax
    mov [rect], rax
    mov [adrbox], rax
    mov [types], rax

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

; PushRing — zapisuje 24-bajtowy Eventpointer do bufora kołowego Events (FIFO)
PushRing:
    ; rcx = type, rdx = timestamp, r8 = data
    push rcx
    push rdx
    mov rax, [rel Events]
    mov rdx, [rax]                  ; wskaźnik na tablicę Eventpointer[]
    cmp rdx, 0
    je .exit

    mov ecx, dword [rax+8]          ; capacity
    mov r9d, dword [rax+12]         ; head

    push rdx
    push rax
    xor rdx, rdx                    ; zerowanie górnej części dzielnej RDX:RAX przed div
    mov rax, r9
    inc rax
    div rcx                         ; div rcx: RDX = (head + 1) % capacity
    pop rax
    cmp edx, [rax+16]               ; jeśli (head + 1) % cap == tail, bufor jest pełny
    je .exit2
    mov [rax+12], edx
    pop rdx

    lea rax, [r9+r9*2]              ; r9 * 3, a niżej * 8 => r9 * 24 (sizeof Eventpointer)
    lea rax, [rdx+rax*8]
    pop rdx
    pop rcx
    mov [rax], rcx ; type
    mov [rax+8], r8 ; data
    mov [rax+16], rdx ; timestep

    ret

.exit:
    add rsp, 16
    ret

.exit2:
    add rsp, 24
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
    movzx r8d, r8w
    push r8
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r8
    mov edx, eax
    mov rcx, 17 ; type WindowSize
    call PushRing
    xor rax, rax
    pop r10
    ret

s_SETFOCUS:                         ; id 0x0007: read Caps Lock state
    sub rsp, 32
    mov ecx, 0x14
    call GetKeyState
    add rsp, 32
    and eax, 1
    shl eax, 4
    mov [modstate], eax
    xor eax, eax
    pop r10
    ret
s_KILLFOCUS:                        ; id 0x0008: drop Shift/Ctrl/Alt
    and dword [modstate], 0x10
    jmp s_Windows

s_Close: ; id 0x0010 = 16
    sub rsp, 32
    call GetMessageTime
    add rsp, 32
    xor r8, r8
    mov edx, eax
    mov rcx, 16 ; type WindowClose
    call PushRing
    xor rax, rax
    pop r10
    ret

s_GETMINMAXINFO: ; id 0x0024 = 36
    test r9, r9
    jz .min_done
    mov eax, dword [minWidth]
    test eax, eax
    jz .min_h
    mov dword [r9 + 24], eax
.min_h:
    mov eax, dword [minHeight]
    test eax, eax
    jz .min_done
    mov dword [r9 + 28], eax
.min_done:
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
    movsx rsi, r10w ; rsi = x
    shr r10, 16
    movsx rdi, r10w ; rdi = y

    sub rsp, 40
    mov rdx, [rect]
    call GetWindowRect
    add rsp, 40
    mov rdx, [rect]

    sub rsp, 16                 
    movzx r8d, byte [rel boundssize] ; resize border thickness (default 8 px)
    mov eax, dword [rdx]        ; left + boundssize
    add eax, r8d
    mov dword [rsp], eax
    mov eax, dword [rdx+4]      ; top + boundssize
    add eax, r8d
    mov dword [rsp+4], eax
    mov eax, dword [rdx+8]      ; right - boundssize
    sub eax, r8d
    mov dword [rsp+8], eax
    mov eax, dword [rdx+12]     ; bottom - boundssize
    sub eax, r8d
    movsxd rax, eax

    cmp rdi, rax                ; bottom
    jge .chek_bottom
    cmp edi, dword [rsp+4]      ; top
    jle .chek_top
    cmp esi, dword [rsp+8]      ; right
    jge .exit_11
    cmp esi, dword [rsp]        ; left
    jle .exit_10
; somting
    ; 20 HTCLOSE, 9 HTMAXBUTTON, 8 HTMINBUTTON, 2 HTCAPTION
    ; Close window, full screen, minimalized window, move window
    ; registers free: r10, rax, rdx???, r9???
    ; registers full: RCX = hWnd, 
    mov eax, dword [rdx]            ; (movzx r64, m32 does not exist)
    sub si, ax
    mov eax, dword [rdx+4]
    sub di, ax

    ; Pętla po prostokątach ibox (każdy wpis ma 17 B: 16 B Rect + 1 B kod HT_*).
    ; Jeśli trafiono HTCAPTION (2), zapamiętujemy w rcx i szukamy dalej (np. HTCLOSE=20 ma priorytet).
    mov r10, [adrbox]
    movzx rax, word [r10]
    push rcx
    sub rax, 2
    mov rcx, 17
    xor rdx, rdx
    div rcx                         ; liczba prostokątów = (totalBytes - 2) / 17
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
    movzx r9d, byte [r10 + 16] ; type (r9: rax is the loop counter)
    ;push 'a'
    ;mov rcx, rsp
    ;mov rdx, 1
    ;call write
    ;pop rax
    cmp r9, 2
    mov rcx, 2
    je .loop2
    mov rax, r9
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

s_SIZING: ; id 0x0214 = 532
    movzx r8d, r8w
    mov rcx, r8
    shl rcx, 32
    mov cl, 22 ; type
    push rcx
    movzx r8d, word [r9]        ; bits 0-15:  left

    movzx eax, word [r9 + 4]    ; bits 16-31: top
    shl   eax, 16
    or    r8d, eax

    movzx eax, word [r9 + 8]    ; bits 32-47: right
    shl   rax, 32
    or    r8, rax

    movzx eax, word [r9 + 12]   ; bits 48-63: bottom
    shl   rax, 48
    or    r8, rax

    push r8
    sub rsp, 32
    call GetMessageTime
    add rsp, 32
    pop r8
    pop rcx
    mov edx, eax
    call PushRing
    xor rax, rax
    pop r10
    ret

s_ENTERSIZEMOVE: ; id 0x0231 = 561
    sub rsp, 32
    call GetMessageTime
    add rsp, 32
    mov edx, eax
    mov rcx, 20
    xor r8, r8
    call PushRing
    xor rax, rax
    pop r10
    ret
s_EXITSIZEMOVE: ; id 0x0232 = 562
    sub rsp, 32
    call GetMessageTime
    add rsp, 32
    mov edx, eax
    mov rcx, 21
    xor r8, r8
    call PushRing
    xor rax, rax
    pop r10
    ret

s_MOUSEMOVE: ; id 0x0200 = 512
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    mov rcx, 5 ; MouseMove
    call PushRing
    xor rax, rax
    pop r10
    ret

s_SYSKEYDOWN: ; id 0x0104 = 260
s_KEYDOWN: ; id 0x0100 = 256
    movzx r8d, r8w
    push r8
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r8 ; data
    mov edx, eax ; time step
    mov rcx, 1 ; KeyboardDOWN
    call PushRing
    xor rax, rax
    pop r10
    ret

s_SYSKEYUP: ; id 0x0105 = 261
s_KEYUP: ; id 0x0101 = 257
    movzx r8d, r8w
    push r8
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r8 ; data
    mov edx, eax ; time step
    mov rcx, 2 ; KeyboardUP
    call PushRing
    xor rax, rax
    pop r10
    ret

s_LBUTTONDOWN:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 1 ; data
    mov rcx, 3 ; MouseDOWN
    call PushRing
    xor rax, rax
    pop r10
    ret

s_LBUTTONUP:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 1 ; data
    mov rcx, 4 ; MouseUP
    call PushRing
    xor rax, rax
    pop r10
    ret

s_RBUTTONDOWN:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 2 ; data
    mov rcx, 3 ; MouseDOWN
    call PushRing
    xor rax, rax
    pop r10
    ret

s_RBUTTONUP:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 2 ; data
    mov rcx, 4 ; MouseUP
    call PushRing
    xor rax, rax
    pop r10
    ret

s_MBUTTONDOWN:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 4 ; data
    mov rcx, 3 ; MouseDOWN
    call PushRing
    xor rax, rax
    pop r10
    ret

s_MBUTTONUP:
    push r9
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r9
    mov edx, eax ; time step
    mov r8d, r9d
    shl r8, 16
    mov r8w, 4 ; data
    mov rcx, 4 ; MouseUP
    call PushRing
    xor rax, rax
    pop r10
    ret

s_MOUSEWHEEL: ; id 0x020A = 522
    shr r8d, 16                     ; HIWORD(wParam) = signed wheel delta
    movzx eax, r8w
    mov r8d, r9d
    shl r8, 16
    mov r8w, ax                     ; data = delta | (screenX << 16) | (screenY << 32)
    push r8
    sub rsp, 40
    call GetMessageTime
    add rsp, 40
    pop r8
    mov edx, eax                    ; timestamp
    mov rcx, 6                      ; MouseWheel
    call PushRing
    xor rax, rax
    pop r10
    ret

s_XBUTTONDOWN:
    shr r8d, 16             ; HIWORD(wParam) -> 1 (XBUTTON1) lub 2 (XBUTTON2)
    cmp r8d, 1
    je .xb1_d
    cmp r8d, 2
    jne .xb_ignore_d
    mov eax, 6              ; XBUTTON2 = 6
    jmp .xb_pack_d
.xb1_d:
    mov eax, 5              ; XBUTTON1 = 5
.xb_pack_d:
    mov r8d, r9d            ; R8 = [ 0 | 0 | Y | X ]
    shl r8, 16              ; R8 = [ 0 | Y | X | 0 ]
    mov r8w, ax             ; R8 = [ 0 | Y | X | 5 or 6 ]
    push r8                 
    sub rsp, 40             
    call GetMessageTime
    add rsp, 40
    pop r8                  
    mov edx, eax            ; RDX = timestamp (wyzerowane górne 32 bity)
    mov rcx, 3              ; RCX = MouseDOWN
    call PushRing
.xb_ignore_d:
    xor rax, rax
    pop r10
    ret

s_XBUTTONUP:
    shr r8d, 16             ; HIWORD(wParam) -> 1 (XBUTTON1) or 2 (XBUTTON2)
    cmp r8d, 1
    je .xb1_u
    cmp r8d, 2
    jne .xb_ignore_u
    mov eax, 6              ; XBUTTON2 = 6
    jmp .xb_pack_u
.xb1_u:
    mov eax, 5              ; XBUTTON1 = 5
.xb_pack_u:
    mov r8d, r9d            ; R8 = [ 0 | 0 | Y | X ]
    shl r8, 16              ; R8 = [ 0 | Y | X | 0 ]
    mov r8w, ax             ; R8 = [ 0 | Y | X | 5 or 6 ]
    push r8                 
    sub rsp, 40             
    call GetMessageTime
    add rsp, 40
    pop r8                 
    mov edx, eax            ; RDX = timestamp
    mov rcx, 4              ; RCX = MouseUP
    call PushRing
.xb_ignore_u:
    xor rax, rax
    pop r10
    ret