_root.attachMovie("explosion2","esplode" + _global.pnum,_global.pnum + 10000);
_root["esplode" + _global.pnum]._x = this._parent._x;
_root["esplode" + _global.pnum]._y = this._parent._y;
_global.pnum++;
_root.explosion.start();
