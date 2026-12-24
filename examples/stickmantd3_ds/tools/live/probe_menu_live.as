var shotAt = [140, 200, 260, 320, 380, 440, 500, 560, 620, 680, 740, 800];
function swordInfo(){
    var s = "";
    try {
        for (var i = 0; i < 10; i++) {
            var m = _root.swordshit["sword" + i];
            if (m == undefined) { s += " s" + i + "=undef"; continue; }
            s += " s" + i + "[" + Math.round(m._x) + "," + Math.round(m._y) + "," + m.action + ",hp" + m.health + ",fr" + m.man._currentframe + ",d" + m.getDepth() + "]";
        }
    } catch (e) { s += " ERR:" + e; }
    return s;
}
function flashInfo(){
    var s = "";
    try {
        var h = _root.house;
        for (var i = 0; i < 3; i++) {
            var f = h["flash" + i];
            s += " f" + i + "[fr" + f._currentframe + ",a" + Math.round(f._alpha) + "]";
        }
    } catch (e) { s += " ERR:" + e; }
    return s;
}
var stabbed = false;
function probe(){
    var f = gframe;
    if (f == 60) { _root.gotoAndStop(3); }
    for (var k = 0; k < shotAt.length; k++) {
        if (f == shotAt[k]) {
            var mm = "";
            try { mm = "ant_fr=" + _root.mainmenu.instance32._currentframe + " mainmenu_fr=" + _root.mainmenu._currentframe + " mm_x=" + _root.mainmenu._x + " mm_y=" + _root.mainmenu._y; } catch (e) { mm = "ERR " + e; }
            shot("later" + (f - 60));
            send("state" + f, mm + " |" + swordInfo() + " |" + flashInfo());
        }
    }
    if (f > 60 && f % 51 == 0 && f < 400) {
        send("mid" + f, swordInfo() + " |" + flashInfo());
    }
    if (f == 820) { send("done", f); }
}