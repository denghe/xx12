onClipEvent(load){
   bitnum = 8;
   grav = 1;
   xspeed = Math.random() * 2 - 1;
   yspeed = -1;
   propspeed = 2;
   i = 0;
   while(i < bitnum)
   {
      this._parent["bit" + i].xspeed = Math.random() * 20 - 10 + this._parent._parent.speed * 5;
      this._parent["bit" + i].yspeed = Math.random() * 10 - 30;
      this._parent["bit" + i].rot = Math.random() * 6 - 3;
      i++;
   }
}
