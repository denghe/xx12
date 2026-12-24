onClipEvent(enterFrame){
   if(_global.daygo == true)
   {
      this._x += xspeed;
      if(stopp == false)
      {
         this._y += yspeed;
         yspeed += this._parent.grav;
      }
      if(this._y > this._parent.ground)
      {
         yspeed = (- yspeed) * this._parent.bouncy;
         xspeed *= 0.98;
         rotspeed *= 0.5;
         if(Math.abs(yspeed) < 1)
         {
            stopp = true;
         }
      }
      this._rotation += rotspeed;
      num++;
      if(num > this._parent.fade)
      {
         A -= this._parent.fadeout;
         if(A < this._parent.fadeout)
         {
            _global.jeepreset(this._parent._parent._name);
         }
      }
   }
}
