onClipEvent(enterFrame){
   i = 0;
   while(i < bitnum)
   {
      this._parent["bit" + i]._rotation += this._parent["bit" + i].rot;
      this._parent["bit" + i]._x += this._parent["bit" + i].xspeed;
      this._parent["bit" + i]._y += this._parent["bit" + i].yspeed;
      this._parent["bit" + i].yspeed += grav;
      if(this._parent["bit" + i].yspeed > 20)
      {
         this._parent["bit" + i]._alpha -= 3;
         if(this._parent["bit" + i]._alpha < 3)
         {
            _global.apachereset(this._parent._parent._name);
         }
      }
      i++;
   }
   this._x += xspeed;
   this._rotation += xspeed * 0.3;
   xspeed += xspeed * (propspeed * 0.05);
   this._y += yspeed;
   yspeed -= propspeed;
}
