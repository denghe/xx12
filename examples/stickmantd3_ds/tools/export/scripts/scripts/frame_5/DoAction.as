_root.birds.stop();
birds.start();
birds.onSoundComplete = function()
{
   birds.start();
};
_global.sunspeed = 0.00085 - _global.day / 150000;
if(_global.sunspeed < 0.0005)
{
   _global.sunspeed = 0.0005;
}
if(_global.livingdaylights == true)
{
   _global.sunspeed *= 2;
}
if(_global.infiniteday == true)
{
   _global.sunspeed = 0;
}
_global.daygo = true;
_global.guydepthnum = 2000;
_global.dao12firerate = _global.dao12waitnum - _global.dao12wait;
wallbuff = 20;
skymax = 20;
skynum = 0;
fps = 0;
second = 0;
blitzcount = _global.blitzwait;
_root.gun1.gotoAndStop(_global.gun1);
_root.gun2.gotoAndStop(_global.gun2);
c = new Color(_root.gun2);
c.setTint(255,255,255,100);
c = new Color(_root.bkg.sun);
c.setTint(255,255,255,0);
_root.gun2._alpha = 40;
_global.ammo = _global[_global.gun + "maxammo"];
_global.skypos();
if(_global.gametype == 1)
{
   _global.setguys();
}
else
{
   _root.truck0.unloadMovie();
}
if(_global.gametype == 2)
{
   _root.attachMovie("flagblue","flagblue",5002);
   _root.flagblue._x = 467;
   _root.flagblue._y = 266;
   _root.attachMovie("flagred","flagred",5001);
   _root.flagred._x = 80;
   _root.flagred._y = 299;
   _global.highX = _root.flagred._x - (_root.flagred._y - _root.wall._y) * 0.5;
}
if(_global.gametype == 3)
{
   _root.spartatext.removeMovieClip();
   _root.attachMovie("spartatext","spartatext",5000);
   _root.spartatext._x = 435;
   _root.spartatext._y = 60;
   _root.spartatext.num = "0";
}
if(_global.gametype == 4 or _global.gametype == 2)
{
   _global.ztimer = 0;
   _global.zseconds = 0;
   _global.zminutes = 0;
   _root.spartatext.removeMovieClip();
   _root.attachMovie("spartatext","spartatext",5000);
   _root.spartatext._x = 445;
   _root.spartatext._y = 60;
   _root.spartatext.num = "0:00";
}
if(_global.gametype == 5)
{
   _root.gun1._alpha = 0;
   _root.gun2._alpha = 0;
}
if(_global.gametype == 7)
{
   _root.gotoAndStop("fisty");
}
i = 0;
while(i < _global.twrslots)
{
   _root["twrslot" + i].tower.sync();
   i++;
}
swordhitx = 10;
swordhity = 18;
gunnerhitx = 10;
gunnerhity = 18;
termhitx = 12;
termhity = 24;
jeephitx = 30;
jeephity = 20;
tankhitx = 50;
tankhity = 25;
truckhitx = 75;
truckhity = 25;
jethitx = 12;
jethity = 20;
apachehitx = 32;
apachehity = 20;
mechhitx = 30;
mechhity = 65;
if(_global.gametype != 5)
{
   j = 0;
   while(j < _global.enemynum)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         if(!(type == "plane" or type == "truck"))
         {
            _root.attachMovie(type,type + i,_global.guydepthnum);
            _global.guydepthnum++;
         }
         _global[type + "reset"](type + i);
         if(_global.moonraker == true)
         {
            _root[type + i]._xscale = -100;
         }
         i++;
      }
      j++;
   }
}
_root.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      if(_global.gametype == 4 or _global.gametype == 2)
      {
         if(_global.dead == false)
         {
            _global.ztimer = _global.ztimer + 1;
            if(_global.ztimer > 31)
            {
               _global.ztimer = 0;
               _global.zseconds = _global.zseconds + 1;
               if(_global.zseconds > 59)
               {
                  _global.zseconds = 0;
                  _global.zminutes = _global.zminutes + 1;
               }
               if(_global.zseconds > 9)
               {
                  _root.spartatext.num = _global.zminutes + ":" + _global.zseconds;
               }
               else
               {
                  _root.spartatext.num = _global.zminutes + ":0" + _global.zseconds;
               }
            }
            if(_global.gametype == 4 and _global.zminutes * 60 + _global.zseconds >= _global.ztarget)
            {
               c = new Color(_root.spartatext);
               c.setTint(0,100,200,100);
            }
         }
      }
      if(_global.gametype == 5)
      {
         _root.Mtimer = _root.Mtimer + 1;
         if(M[_root.Mtimer] > 0)
         {
            type = "sword";
            i = _global[type + "num"];
            _global[type + "num"] += 1;
            _root.attachMovie(type,type + i,_global.guydepthnum);
            _root[type + i].note = M[_root.Mtimer];
            _global.guydepthnum = _global.guydepthnum + 1;
            _global[type + "reset"](type + i);
            if(_root.Mtimer == _global.Mlast)
            {
               _global.lastman = type + i;
            }
         }
      }
      if(_global.pnum > 1000)
      {
         _global.pnum = 0;
      }
      if(_global.gun == "shotgun" or _global.gun == "dao12" or _global.gun == "quaker")
      {
         if(_global[_global.gun + "waitnum"] < 30)
         {
            _global[_global.gun + "waitnum"]--;
            if(_global[_global.gun + "waitnum"] < _global[_global.gun + "wait"])
            {
               _global[_global.gun + "waitnum"] = 30;
            }
         }
      }
      if(_global.reloading == true)
      {
         if(_global.gun == "shotgun" or _global.gun == "quaker")
         {
            _global[_global.gun + "reloadnum"]--;
            if(_global[_global.gun + "reloadnum"] < _global[_global.gun + "reload"])
            {
               _global[_global.gun + "reloadnum"] = 30;
               _global.giveammo(_global["ammo" + _global.gunout] + 1);
               if(_global["ammo" + _global.gunout] >= _global[_global.gun + "maxammo"])
               {
                  _global.reloading = false;
               }
               _root.shotgunreload.start();
            }
         }
         else
         {
            _global.reloadprog += _global[_global.gun + "reload"];
            _root.ammobar.bar._xscale = _global.reloadprog;
            if(_global.reloadprog > 100)
            {
               _global.reloading = false;
               _global.giveammo(_global[_global.gun + "maxammo"]);
               _global["reloadprog" + _global.gunout] = 0;
               _global.reloadprog = 0;
               if(_global.gun == "minigun")
               {
                  _root.minireloadFINISH.start();
               }
               else
               {
                  _root.reloadFINISH.start();
               }
            }
         }
      }
      else
      {
         if(_global.gun == "minigun")
         {
            if(_global.mininum > 0)
            {
               _global.mininum = _global.mininum + 1;
               if(_global.mininum > _global.miniwait)
               {
                  _global.autofiring = true;
               }
            }
         }
         if(_global.gun == "chainsaw" and _global["ammo" + _global.gunout] < _global[_global["gun" + _global.gunout] + "maxammo"] and _global.autofiring == false)
         {
            _global.chainsawreloadnum = _global.chainsawreloadnum - 1;
            if(_global.chainsawreloadnum < _global.chainsawreloadto)
            {
               _global.giveammo(_global["ammo" + _global.gunout] + 1);
               _global.chainsawreloadnum = 10;
            }
         }
         if(_global.autofiring == true)
         {
            _global.autonum = _global.autonum + 1;
            if(_global.autonum > _global[_global.gun + "firerate"])
            {
               _global.fire();
               if(_global.gun == "minigun")
               {
                  _global.fire();
               }
               _global.autonum = 0;
            }
         }
      }
      if(_global.blitz == false and _global.gametype != 5)
      {
         if(_global.dead == false)
         {
            _global.sunpos += _global.sunspeed;
            skynum++;
            if(skynum > skymax)
            {
               skynum = 0;
               _global.skypos();
            }
            if(_global.sunpos > _global.sunend)
            {
               _global.dayover();
            }
         }
         _root.bkg.sun._x = Math.sin(sunpos) * 300;
         _root.bkg.sun._y = 100 + Math.cos(sunpos) * 300;
      }
      else
      {
         blitzcount++;
         if(blitzcount > _global.blitzwait)
         {
            type = _global.blitztype;
            i = _global[type + "num"];
            _global[type + "num"] += 1;
            _root.attachMovie(type,type + i,_global.guydepthnum);
            _global.guydepthnum = _global.guydepthnum + 1;
            _global[type + "reset"](type + i);
            blitzcount = 0;
         }
      }
      i = 0;
      while(i < _global.swordnum)
      {
         s = "sword" + i;
         if(_root[s].sat == true)
         {
            _global.dosat(s,"sword");
         }
         else
         {
            if(_root[s].action == "walk")
            {
               if(_root[s]._x > _root[s].Tx)
               {
                  if(_global.gametype == 5)
                  {
                     removeMovieClip(_root[s]);
                     _global.musicshots = _global.musicshots + 1;
                     _root.fuckup();
                     if(s == _global.lastman and _global.dead == false)
                     {
                        _global.youwin();
                        _global.score = Math.floor(_global.musichits / _global.musicshots * 100) + "%";
                        _global.scoretype = "Hit Percentage";
                     }
                  }
                  else
                  {
                     _root[s].action = "attack";
                     _root[s].man.gotoAndPlay("attack");
                  }
               }
               _root[s]._x += _root[s].speed;
            }
            if(_root[s].onfire == true and _root[s].health > 0)
            {
               _global.enemyhit(i,_root[s].flamedmg,"sword");
            }
            if(_root[s].health < 0)
            {
               _root[s].onfire = false;
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.gunnernum)
      {
         g = "gunner" + i;
         if(_root[g].sat == true)
         {
            _global.dosat(g,"gunner");
         }
         else
         {
            if(_root[g].action == "walk")
            {
               if(_root[g]._x > _root[g].Tx)
               {
                  _root[g].action = "attack";
                  _root[g].man.gotoAndPlay("attack");
               }
               _root[g]._x += _root[g].speed;
            }
            if(_root[g].onfire == true)
            {
               _global.enemyhit(i,_root[g].flamedmg,"gunner");
               if(_root[g].health < 0)
               {
                  _root[g].onfire = false;
               }
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.termnum)
      {
         t = "term" + i;
         if(_root[t].sat == true)
         {
            _global.dosat(t,"term");
         }
         else
         {
            if(_root[t].action == "walk")
            {
               if(_global.gametype == 2)
               {
                  if(_global.zminutes > 0)
                  {
                     if(_root[t]._x > _root[t].Tx)
                     {
                        _root[t].action = "attack";
                        _root[t].man.gotoAndPlay("attack");
                     }
                     _root[t]._x += _root["term" + i].speed;
                  }
               }
               else
               {
                  if(_root[t]._x > _root[t].Tx)
                  {
                     _root[t].action = "attack";
                     _root[t].man.gotoAndPlay("attack");
                  }
                  _root[t]._x += _root["term" + i].speed;
               }
            }
            if(_root[t].onfire == true)
            {
               _global.enemyhit(i,_root[t].flamedmg,"term");
               if(_root[t].health < 0)
               {
                  _root[t].onfire = false;
               }
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.jeepnum)
      {
         j = "jeep" + i;
         if(_root[j].sat == true)
         {
            _global.dosat(j,"jeep");
         }
         else
         {
            if(_root[j].action == "walk")
            {
               if(_root[j]._x > _root[j].Tx)
               {
                  _root[j].speed *= 0.9;
                  if(_root[j].speed < 0.1 and _root[j].man._currentframe < 55)
                  {
                     _root[j].speed = 0;
                     _root[j].action = "attack";
                     _root[j].man.gotoAndPlay("attack");
                  }
               }
               if(_root[j]._x > -250 and _root[j].sounded == false)
               {
                  _root[j].sounded = true;
                  _root.jeepgo.start();
               }
               _root[j]._x += _root[j].speed;
            }
            if(_root[j].onfire == true)
            {
               _global.enemyhit(i,_root[j].flamedmg * 2,"jeep");
               if(_root[j].health < 0)
               {
                  _root[j].onfire = false;
               }
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.tanknum)
      {
         t = "tank" + i;
         if(_root[t].sat == true)
         {
            _global.dosat(t,"tank");
         }
         else if(_root[t].action == "walk")
         {
            if(_root[t]._x > _root[t].Tx)
            {
               _root[t].speed *= 0.9;
               if(_root[t].speed < 0.2)
               {
                  _root[t].speed = 0;
                  _root[t].action = "attack";
               }
               _root[t].man.gotoAndPlay("attack");
            }
            _root[t]._x += _root[t].speed;
         }
         i++;
      }
      _root.truck0.wait++;
      if(_root.truck0.wait > _global.truckfreq)
      {
         _root.truck0.going = true;
         _root.truck0.wait = 0;
      }
      if(_root.truck0.going == true)
      {
         t = "truck0";
         if(_root[t].sat == true)
         {
            _global.enemyhit(0,999,"truck");
         }
         if(_root[t].action == "walk")
         {
            if(_root[t]._x > _root[t].Tx)
            {
               _root[t].speed = 0;
               _root[t].action = "attack";
               _root[t].man.gotoAndPlay("attack");
            }
            _root[t]._x += _root[t].speed;
         }
         if(_root[t].onfire == true)
         {
            _global.enemyhit(i,_root[t].flamedmg,"truck");
            if(_root[t].health < 0)
            {
               _root[t].onfire = false;
            }
         }
      }
      i = 0;
      while(i < _global.jetnum)
      {
         t = "jet" + i;
         if(_root[t].action == "walk")
         {
            if(_root[t]._x > _root[t].Tx)
            {
               _root[t].speed *= 0.96;
               if(_root[t].speed < 0.1 and _root[t].man._currentframe == 1)
               {
                  _root[t].speed = 0;
                  _root[t].action = "attack";
                  _root[t].anum = 70;
               }
            }
            _root[t]._x += _root[t].speed;
         }
         _root[t].hnum += _root[t].hspeed;
         _root[t]._x += Math.sin(_root[t].hnum) * _root[t].hamt;
         _root[t]._y += Math.cos(_root[t].hnum) * _root[t].hamt;
         _root[t]._y += _root[t].yspeed;
         _root[t]._x += _root[t].xspeed;
         if(_root[t].action == "attack")
         {
            _root[t].anum++;
            if(_root[t].anum > _root[t].amax)
            {
               _root[t].anum = 0;
               _root.attachMovie("jmissile","jmissile" + _global.pnum + 10000,_global.pnum + 10000);
               _root["jmissile" + _global.pnum + 10000]._x = _root[t]._x;
               _root["jmissile" + _global.pnum + 10000]._y = _root[t]._y + 6;
               _root["jmissile" + _global.pnum + 10000].rad = rad;
               _root["jmissile" + _global.pnum + 10000].dmg = dmg;
               _global.pnum = _global.pnum + 1;
               firenum = 0;
            }
         }
         if(_root[t].action == "dead")
         {
            if(_root[t].xspeed == 0)
            {
               _root[t].xspeed = Math.random() - 0.5;
            }
            _root[t].xspeed *= 1.08;
            _root[t]._rotation = _root[t].xspeed * 3;
            _root[t].man.shadow._alpha = 0;
            _root[t].yspeed -= 0.3;
            if(_root[t]._y < -50)
            {
               _global.jetreset(t);
            }
         }
         if(_root[t].onfire == true)
         {
            _global.enemyhit(i,_global.flamerdmg,"jet");
            if(_root[t].health < 0)
            {
               _root[t].onfire = false;
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.apachenum)
      {
         t = "apache" + i;
         if(_root[t].action == "walk")
         {
            if(_root[t]._x > _root[t].Tx)
            {
               _root[t].speed *= 0.96;
               if(_root[t].speed < 0.1 and _root[t].man._currentframe == 1)
               {
                  _root[t].speed = 0;
                  _root[t].action = "attack";
                  _root[t].anum = 70;
               }
            }
            _root[t]._rotation += (_root[t].speed * 3 - _root[t]._rotation) * 0.1;
            _root[t]._x += _root[t].speed;
         }
         _root[t].hnum += _root[t].hspeed;
         _root[t]._x += Math.sin(_root[t].hnum) * _root[t].hamt;
         _root[t]._y += Math.cos(_root[t].hnum) * _root[t].hamt;
         if(_root[t].action == "attack")
         {
            _root[t].anum++;
            if(_root[t].anum > _root[t].amax)
            {
               _root[t].anum = 0;
               _root.attachMovie("amissile","amissile" + _global.pnum + 10000,_global.pnum + 10000);
               _root["amissile" + _global.pnum + 10000]._x = _root[t]._x;
               _root["amissile" + _global.pnum + 10000]._y = _root[t]._y + 6;
               _root["amissile" + _global.pnum + 10000].rad = rad;
               _root["amissile" + _global.pnum + 10000].dmg = dmg;
               _global.pnum = _global.pnum + 1;
               firenum = 0;
            }
         }
         if(_root[i].onfire == true)
         {
            _global.enemyhit(i,_global.flamerdmg,"apache");
            if(_root[i].health < 0)
            {
               _root[i].onfire = false;
            }
         }
         i++;
      }
      i = 0;
      while(i < _global.mechnum)
      {
         t = "mech" + i;
         if(_root[t].sat == true)
         {
            _global.dosat(t,"mech");
         }
         else
         {
            if(_root[t].action == "walk")
            {
               _root[t]._x += _root[t].man.speed;
               _root[t].man.speed += _root[t].man.inc;
               if(_root[t].man.speed > _root[t].man.speedmax)
               {
                  _root[t].man.speed = _root[t].man.speedmax;
               }
               if(_root[t]._x - (_root[t]._y - _root.wall._y) * 0.5 < _root[t].man.mstop and _root[t]._x - (_root[t]._y - _root.wall._y) * 0.5 > _root[t].man.mstart)
               {
                  _root[t].man.mnum++;
                  if(_root[t].man.mnum == _root[t].man.mmax1)
                  {
                     _root[t].man.firemissile();
                  }
                  if(_root[t].man.mnum == _root[t].man.mmax2)
                  {
                     _root[t].man.firemissile();
                  }
                  if(_root[t].man.mnum == _root[t].man.mmax3)
                  {
                     _root[t].man.firemissile();
                     _root[t].man.mnum = 0;
                  }
               }
               if(_root[t]._x - (_root[t]._y - _root.wall._y) * 0.5 > _root[t].man.wallbuff)
               {
                  _root[t].man.gotoAndStop("idle");
                  _root[t].action = "attack";
               }
            }
            if(_root[t].action == "dead")
            {
               j = 0;
               while(j < 5)
               {
                  _root[t].man["p" + j]._x += _root[t].man["p" + j].xspeed;
                  _root[t].man["p" + j]._y += _root[t].man["p" + j].yspeed;
                  _root[t].man["p" + j]._rotation += _root[t].man["p" + j].xspeed * 2;
                  _root[t].man["p" + j].xspeed *= _root[t].man.Pdecel;
                  _root[t].man["p" + j].yspeed += _root[t].man.Pgrav;
                  if(_root[t].man["p" + j]._y > _root[t].man.Pground)
                  {
                     _root[t].man["p" + j]._y = _root[t].man.Pground;
                     _root[t].man["p" + j].xspeed = 0;
                  }
                  j++;
               }
               _root[t].fadenum++;
               if(_root[t].fadenum > _root[t].fadewait)
               {
                  _root[t]._alpha -= _root[t].fadespeed;
                  if(_root[t]._alpha < _root[t].fadespeed)
                  {
                     _global.mechreset(t);
                  }
               }
            }
            else if(_root[t]._x > 200)
            {
               _root[t].man.gunnum++;
               if(_root[t].man.gunnum > _root[t].man.gunwait)
               {
                  _root[t].man.body.gun.play();
               }
            }
         }
         i++;
      }
      if(_global.gunmen > 0)
      {
         if(_global.gunmanfirenum > _global.gunmanint)
         {
            _global.gunmanfire();
            _global.gunmanfirenum = 0;
         }
         _global.gunmanfirenum = _global.gunmanfirenum + 1;
      }
      if(_global.repairmen > 0)
      {
         _global.repairmanfixnum = _global.repairmanfixnum + 1;
         if(_global.repairmanfirenum > _global.repairmanint)
         {
            if(_global.health < _global.maxhealth)
            {
               _global.repairamt += 1;
               _global.dmghouse(-1);
            }
            _global.repairmanfirenum = 0;
         }
         _global.repairmanfirenum = _global.repairmanfirenum + 1;
      }
      if(_global.gametype == 2)
      {
         _global.CF();
      }
      if(_global.shakin == true and _global.effects == true)
      {
         _root._x = random(shake) - shake / 2;
         _root._y = random(shake) - shake / 2;
         _global.shake -= 0.5;
         if(_global.shake < 1)
         {
            _root._x = 0;
            _root._y = 0;
            _global.shake = 0;
            _global.shakin = false;
         }
      }
      else
      {
         _root._x = 0;
         _root._y = 0;
      }
      if(_global.gametype == 3)
      {
         if(_global.spartanskilled > 299 and _global.dead == false)
         {
            _global.spartanskilled = 300;
            _global.spartatext.num = 300;
            _root.kongregateScores.setMode(_global.gametypelabel + _global.diff);
            _root.kongregateScores.submit(1);
            _global.score = "";
            _global.scoretype = "";
            _global.youwin();
         }
      }
   }
   fps++;
   if(new Date().getSeconds() != second)
   {
      second = new Date().getSeconds();
      _root.Fps = fps;
      fps = 0;
   }
};
_root.onMouseDown = function()
{
   if(_global.daygo == true)
   {
      if(_global["ammo" + _global.gunout] > 0)
      {
         if(_global.gun == "shotgun" or _global.gun == "quaker")
         {
            _global.reloading = false;
         }
         if(_global.reloading == false)
         {
            if(_global.gun == "shotgun" or _global.gun == "minigun" or _global.gun == "dao12" or _global.gun == "gren" or _global.gun == "quaker" or _global.gun == "sat")
            {
               if(_global.gun == "shotgun")
               {
                  if(_global[_global.gun + "waitnum"] == 30)
                  {
                     _global.reloading = false;
                     _global[_global.gun + "reloadnum"] = _global[_global.gun + "reloadbuff"];
                     _global.fire();
                     if(_global[_global.gun + "auto"] == true)
                     {
                        _global.autofiring = true;
                     }
                     _global[_global.gun + "waitnum"] = 29;
                  }
               }
               if(_global.gun == "dao12")
               {
                  if(_global[_global.gun + "waitnum"] == 30 and _global.reloading == false)
                  {
                     _global.fire();
                     if(_global[_global.gun + "auto"] == true)
                     {
                        _global.autofiring = true;
                     }
                     _global[_global.gun + "waitnum"] = 29;
                  }
               }
               if(_global.gun == "minigun")
               {
                  _global.mininum = 1;
                  _root.ministart.start();
               }
               if(_global.gun == "gren")
               {
                  _global.firegrenade();
               }
               if(_global.gun == "sat")
               {
                  _global.firesat();
               }
               if(_global.gun == "quaker")
               {
                  if(_global[_global.gun + "waitnum"] == 30)
                  {
                     _global.reloading = false;
                     _global[_global.gun + "reloadnum"] = _global[_global.gun + "reloadbuff"];
                     _global.quakerfire();
                     if(_global[_global.gun + "auto"] == true)
                     {
                        _global.autofiring = true;
                     }
                     _global[_global.gun + "waitnum"] = 29;
                  }
               }
            }
            else if(_global.reloading == false)
            {
               _global.fire();
               _root.redicle.Trot = -26;
               if(_global[_global.gun + "auto"] == true)
               {
                  _global.autofiring = true;
               }
               if(_global.gun == "chainsaw")
               {
                  _root.chainsawStart.start();
               }
            }
         }
         Mouse.hide();
      }
   }
};
_root.onMouseUp = function()
{
   if(_global.autofiring == true)
   {
      if(_global.gun == "chainsaw")
      {
         _root.chainsawGo.stop();
         _root.chainsawFinish.start();
      }
   }
   _global.autofiring = false;
   _global.mininum = 0;
   _root.redicle.Trot = 0;
};
stop();
