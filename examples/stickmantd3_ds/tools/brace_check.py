s = open(r'C:\Codes\xx12\examples\stickmantd3_ds\src\game.cpp', encoding='utf-8').read()
bal = 0; line = 1; i = 0; state = 0
fn_start = False
while i < len(s):
    c = s[i]; n = s[i+1] if i+1 < len(s) else ''
    if c == '\n':
        line += 1
        if state == 3: state = 0
        fn_start = False
    elif state == 3: pass
    elif state == 4:
        if c == '*' and n == '/': state = 0; i += 1
    elif state == 1:
        if c == '\\': i += 1
        elif c == '"': state = 0
    elif state == 2:
        if c == '\\': i += 1
        elif c == "'": state = 0
    else:
        if c == '/' and n == '/': state = 3; i += 1
        elif c == '/' and n == '*': state = 4; i += 1
        elif c == '"': state = 1
        elif c == "'": state = 2
        elif c == '{':
            bal += 1
            if fn_start:
                print('line', line, 'bal after {', bal)
                fn_start = False
        elif c == '}':
            bal -= 1
            if bal < 0: print('neg at line', line); bal = 0
    if state == 0 and s[i:i+11] == 'void Game::': fn_start = True
    i += 1
print('final bal', bal, 'lines', line)
