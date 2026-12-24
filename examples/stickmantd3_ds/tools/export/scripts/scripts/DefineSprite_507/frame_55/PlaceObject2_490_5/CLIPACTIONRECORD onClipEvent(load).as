onClipEvent(load){
   xspeed = Math.random() * this._parent.xran - this._parent.xran / 2 + this._parent._parent.speed * 5;
   yspeed = (- Math.random()) * this._parent.yran - this._parent.yoff - 20;
   num = 0;
   if(this._parent._parent.dir == 1)
   {
      xspeed = - xspeed;
   }
   rotspeed = Math.random() * this._parent.rotran - this._parent.rotran / 2;
   stopp = false;
   A = 100;
}
