speed = Math.random() * 2 + 3;
angle = 5.5;
this._rotation = -40;
rotspeed = 0.08;
ranX = random(400);
ranY = random(_root.wall._height) + _root.wall._y;
grounded = true;
sinnum = Math.random() * 3.141592653589793 * 2;
sinspeed = Math.random() * 0.3 + 0.02;
sinmod = Math.random() * 0.2 + 0.05;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      speed += 0.2;
      Tx = ranX;
      Ty = ranY;
      x = Tx - this._x;
      y = Ty - this._y;
      if(y < 0)
      {
         arcSide = 0;
      }
      else
      {
         arcSide = 180;
      }
      Tangle = Math.atan(x / y) * -1 * 180 / 3.141592653589793 + arcSide;
      rotangle = Tangle;
      Tangle = Tangle / 180 * 3.141592653589793;
      if(Tangle < 0)
      {
         Tangle += 6.283185307179586;
      }
      angle += (Tangle - angle) * rotspeed;
      sinnum += sinspeed;
      angle2 = angle + Math.sin(sinnum) * sinmod;
      this._x += Math.sin(angle2) * speed;
      this._y -= Math.cos(angle2) * speed;
      x = this._x - lastx;
      y = this._y - lasty;
      if(y < 0)
      {
         arcSide = 0;
      }
      else
      {
         arcSide = 180;
      }
      this._rotation = Math.atan(x / y) * -1 * 180 / 3.141592653589793 + arcSide;
      lastx = this._x;
      lasty = this._y;
      if(this._x < _root.wall._x - 50)
      {
         if(this._y > 350 or this._x < 5 or this._y > Ty)
         {
            _global.missileboom(this._x,this._y,dmg,rad);
            this.removeMovieClip();
         }
      }
      if(_global.mechnum > 0)
      {
         type = "mech";
         hitX = this._x;
         hitY = this._y;
         i = 0;
         while(i < _global[type + "num"])
         {
            if(Math.abs(hitX - _root[type + i]._x) < _root[type + "hitx"] and Math.abs(hitY - _root[type + i]._y) < _root[type + "hity"])
            {
               if(_root[type + i].action != "dead")
               {
                  _global.enemyhit(i,7 * dmg,type,false);
                  _global.missileboom(this._x,this._y,dmg,rad);
                  this.removeMovieClip();
               }
            }
            i++;
         }
      }
   }
   else if(_global.pausing == 0)
   {
      this.removeMovieClip();
   }
};
