birds.stop();
snare.stop();
_global.covered = true;
this.weapon1 = "pistol";
this.weapon2 = "uzi";
this.weapon3 = "shotgun";
this.weapon4 = "scar";
this.weapon5 = "dao12";
this.weapon6 = "flamer";
this.weapon7 = "para";
this.weapon8 = "chainsaw";
this.weapon9 = "gren";
this.weapon10 = "sat";
this.weapon11 = "quaker";
this.weapon12 = "minigun";
this.tower1 = "fan";
this.tower2 = "quake";
this.tower3 = "tesla";
this.tower4 = "missile";
this.tower5 = "laser";
this.tower6 = "flamefag";
this.tower7 = "shield";
this.tower8 = "blank";
this.tower9 = "blank";
this.tower10 = "blank";
this.tower11 = "blank";
this.tower12 = "blank";
sizeX = 25;
sizeY = 18.5;
_root.infobox.gunmen = _global.gunmen;
_root.infobox.repairmen = _global.repairmen;
_global.findshield();
_root.healthbar.bar._xscale = _global.health / _global.maxhealth * 100;
_root.healthbar.numbers.numbers = Math.round(_global.health) + "/" + _global.maxhealth;
_global.ammo = _global[_global.gun + "maxammo"];
_global.giveammo(_global[_global.gun + "maxammo"]);
if(_global.startat == true)
{
   _root.infobox.daynum = "Day " + _global.day;
}
if(_global.gametype == 1 and _global.sandboxing == false)
{
   if(_global.cheated == false and _global.health > 0)
   {
      _root.kongregateScores.setMode("campaign" + _global.diff);
      _root.kongregateScores.submit(_global.day);
   }
}
if(_global.gametype == 2)
{
   _root.infobox.daynum = "Flag";
   this.daytext = "DEFEND!";
   _root.ground.gotoAndStop(2);
}
if(_global.gametype == 3)
{
   _root.infobox.daynum = "Sparta";
   this.daytext = "KILL 300";
}
if(_global.gametype == 4)
{
   _root.infobox.daynum = "Zombies";
   this.daytext = "LAST FOR 2:00";
   _root.zombiescene.gotoAndStop(2);
   i = 0;
   while(i < _global.twrslots)
   {
      _root["twrslot" + i].gotoAndStop("zombie");
      i++;
   }
   _root.money._alpha = 0;
}
if(_global.gametype == 5)
{
   _root.infobox.daynum = "Music";
   this.daytext = "ENTERTAIN!";
   _root.ground.gotoAndStop("music");
   _root.ammobar._alpha = 0;
   _root.money._alpha = 0;
}
if(_global.gametype == 6 and _global.startat == false)
{
   _root.infobox.daynum = "Sandbox";
   this.daytext = "SANDBOX";
}
G[_global.day + "dmgtaken"] = _global.dmgtaken;
G[_global.day + "earnedmoney"] = _global.earnedmoney;
G[_global.day + "tempmoney"] = _global.money;
G[_global.day + "repairamt"] = _global.repairamt;
G[_global.day + "gunmendmgamt"] = _global.gunmendmgamt;
_global.clearinfo = function()
{
   _root.buyscreen.infobox.title.gotoAndStop("blank");
   _root.buyscreen.infobox.info.gotoAndStop("blank");
   _root.buyscreen.infobox.gunicon.gotoAndStop("blank");
   _root.buyscreen.infobox.buybutton.gotoAndStop(3);
   _root.buyscreen.infobox.cost = "";
   _root.buyscreen.infobox.upgrades.gotoAndStop(2);
};
_global.weaponset = function()
{
   i = 1;
   while(i < 13)
   {
      _root.buyscreen["button" + i].weapon = _root["weapon" + i];
      _root.buyscreen["button" + i].gunicon.gotoAndStop(_root["weapon" + i]);
      i++;
   }
   _global.clearinfo();
   _global.gunset = true;
   _global.buttoncheck();
   _root.buyscreen.tabs.gotoAndStop(1);
};
_global.weaponset();
_global.settwrcosts();
_root.wall.gotoAndStop(_global.walllvl);
_global.givemoney(0);
if(_global.gametype == 1)
{
   if(_global.day == 5 and _root.minigames[2] == 1)
   {
      _root.minigames[2] = 2;
      _global.givehelp("minigame");
   }
   if(_global.day == 10 and _root.minigames[3] == 1)
   {
      _root.minigames[3] = 2;
      _global.givehelp("minigame");
   }
   if(_global.day == 15 and _root.minigames[4] == 1)
   {
      _root.minigames[4] = 2;
      _global.givehelp("minigame");
   }
   if(_global.day == 20 and _root.minigames[5] == 1)
   {
      _root.minigames[5] = 2;
      _global.givehelp("minigame");
   }
   if(_global.day == 25 and _root.minigames[7] == 1)
   {
      _root.minigames[7] = 2;
      _global.givehelp("minigame");
   }
   if(_global.day == 30 and _root.minigames[3] == 6)
   {
      _root.minigames[6] = 2;
      _global.givehelp("minigame");
   }
   if(_global.gametype == 1 and _global.sandboxer == false)
   {
      if(_global.day == 10)
      {
         __com_mochibot__("000cbb7b",this,10301,true);
      }
      if(_global.day == 20)
      {
         __com_mochibot__("2d39d6ec",this,10301,true);
      }
      if(_global.day == 30)
      {
         __com_mochibot__("8d86a6df",this,10301,true);
      }
      if(_global.day == 40)
      {
         _global.fisty = true;
         _global.givehelp("fisty");
         _root.kongregateScores.setMode("fisty");
         _root.kongregateScores.submit(_global.diff);
         __com_mochibot__("ec930ecc",this,10301,true);
      }
   }
}
_global.towerset = function()
{
   i = 1;
   while(i < 13)
   {
      _root.buyscreen["button" + i].tower = _root["tower" + i];
      _root.buyscreen["button" + i].gunicon.gotoAndStop(_root["tower" + i]);
      _root.buyscreen["button" + i]._alpha = 100;
      i++;
   }
   _global.gunset = false;
   _global.clearinfo();
   _global.buttoncheck();
   _root.buyscreen.tabs.gotoAndStop(2);
};
_global.upgradecheck = function(gun, type)
{
   u = 1;
   while(u < 4)
   {
      if(_global[gun + "UP" + u] == "na")
      {
         _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 0;
         _root.buyscreen.infobox.upgrades["bar" + u].text.text = "";
         _root.buyscreen.infobox.upgrades["bar" + u].cost = "";
         _root.buyscreen.infobox.upgrades["bar" + u].amt = "";
      }
      else
      {
         _root.buyscreen.infobox.upgrades["bar" + u].text.text = _global[gun + "UP" + u + "name"];
         min = _global[gun + _global[gun + "UP" + u] + "ORIG"];
         max = _global[gun + _global[gun + "UP" + u] + "MAX"] - min;
         if(type == "gun")
         {
            _root.buyscreen.infobox.upgrades["bar" + u].cost = "$" + _global[gun + "UP" + u + "cost"];
            _root.buyscreen.infobox.upgrades["bar" + u].amt = _global[gun + _global[gun + "UP" + u]];
            amt = _global[gun + _global[gun + "UP" + u]] - min;
         }
         else
         {
            _root.buyscreen.infobox.upgrades["bar" + u].cost = "$" + _root[selectedtwr].tower["UP" + u + "cost"];
            _root.buyscreen.infobox.upgrades["bar" + u].amt = _root[selectedtwr].tower[_global[gun + "UP" + u]];
            amt = _root[selectedtwr].tower[_global[gun + "UP" + u]] - min;
         }
         _root.buyscreen.infobox.upgrades["bar" + u].bar.bar._xscale = amt / max * 100;
         _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 100;
      }
      u++;
   }
};
_global.buyupgrade = function(u, gun2, twr)
{
   if(twrselection == false)
   {
      _global.givemoney(- _global[gun + "UP" + u + "cost"]);
      _global[gun + _global[gun + "UP" + u]] += _global[gun + "UP" + u + "inc"];
      _global[gun + "UP" + u + "cost"] = Math.round(_global[gun + "UP" + u + "cost"] * 0.1 * _global.umod) * 10;
      _global.upgradecheck(gun,"gun");
      _global.giveammo(_global[_global.gun + "maxammo"]);
   }
   else
   {
      cost = _root[selectedtwr].tower["UP" + u + "cost"];
      _global.givemoney(- cost);
      _root[selectedtwr + "costs"] += cost;
      trace(_root[selectedtwr + "costs"]);
      _root[selectedtwr].tower[_global[gun + "UP" + u]] += _global[gun + "UP" + u + "inc"];
      _root[selectedtwr].tower["UP" + u + "cost"] = Math.round(cost * 0.1 * _global.umod) * 10;
      _global.upgradecheck(gun,"tower");
   }
   _root.buyshit.start();
   _global.findshield();
   _global.buttoncheck();
};
_global.clearinfo();
this.buyscreen.gunmancost = "$" + _global.gunmancost;
this.buyscreen.repairmancost = "$" + _global.repairmancost;
this.buyscreen.houserepaircost = "$" + _global.houserepaircost;
this.buyscreen.wallcost = "$" + _global.wallcost;
this.buyscreen.button13.gunicon.gotoAndStop(_global.gun1);
this.buyscreen.button14.gunicon.gotoAndStop(_global.gun2);
this.buyscreen.button13.weapon = _global.gun1;
this.buyscreen.button14.weapon = _global.gun2;
this.buyscreen.infobox.upgrades.gotoAndPlay(2);
Mouse.show();
_root.redicle.removeMovieClip();
refreshupgrade = -1;
this.onEnterFrame = function()
{
   hit = 0;
   i = 1;
   while(i < 13)
   {
      if(Math.abs(_root._xmouse - (this.buyscreen["button" + i]._x + this.buyscreen._y)) < sizeX and Math.abs(_root._ymouse - (this.buyscreen["button" + i]._y + this.buyscreen._y)) < sizeY and _root.gunicon.follow == false)
      {
         hit = 1;
         if(_global.gunset == true)
         {
            if(this["weapon" + i] != "blank")
            {
               this.buyscreen["button" + i].ts = 200;
               this.buyscreen["button" + i].swapDepths(_root.buyscreen.getNextHighestDepth());
               if(this.buyscreen["button" + i].down == 1)
               {
                  twrselection = false;
                  gun = this["weapon" + i];
                  this.buyscreen["button" + i].ts = 160;
                  _global.selectedgun = this["weapon" + i];
                  _root.buyscreen.infobox.title.gotoAndStop(this["weapon" + i]);
                  _root.buyscreen.infobox.gunicon.gotoAndStop(this["weapon" + i]);
                  if(_global["have" + this["weapon" + i]] == false)
                  {
                     _root.buyscreen.infobox.cost = "$" + _global[this["weapon" + i] + "cost"];
                     _root.buyscreen.infobox.info.gotoAndStop(this["weapon" + i]);
                     _root.buyscreen.infobox.upgrades.gotoAndStop(2);
                     if(_global.money >= _global[this["weapon" + i] + "cost"])
                     {
                        _root.buyscreen.infobox.buybutton.gotoAndStop(1);
                     }
                     else
                     {
                        _root.buyscreen.infobox.buybutton.gotoAndStop(3);
                     }
                  }
                  else
                  {
                     _root.buyscreen.infobox.info.gotoAndStop("blank");
                     _root.buyscreen.infobox.cost = "";
                     _root.buyscreen.infobox.buybutton.gotoAndStop(2);
                     _root.buyscreen.infobox.upgrades.gotoAndStop(1);
                     _global.upgradecheck(_global.selectedgun,"gun");
                     if(_root.gunicon.follow == false)
                     {
                        _root.gunicon.follow = true;
                        _root.gunicon.hasgun = true;
                        _root.gunicon._alpha = 0;
                        _root.gunicon.origX = _root._xmouse;
                        _root.gunicon.origY = _root._ymouse;
                        _root.gunicon.gotoAndStop(this["weapon" + i]);
                        _root.gunicon.weapon = this["weapon" + i];
                     }
                  }
               }
            }
         }
         else if(this["tower" + i] != "blank")
         {
            this.buyscreen["button" + i].ts = 200;
            this.buyscreen["button" + i].swapDepths(_root.buyscreen.getNextHighestDepth());
            if(this.buyscreen["button" + i].down == 1)
            {
               twrselection = true;
               this.buyscreen["button" + i].ts = 160;
               _global.selectedgun = this["tower" + i];
               gun = this["tower" + i];
               selectedtower = "twrslot" + i;
               _root.buyscreen.infobox.title.gotoAndStop(this["tower" + i]);
               _root.buyscreen.infobox.gunicon.gotoAndStop(this["tower" + i]);
               _root.buyscreen.infobox.cost = "$" + _global["twr" + this["tower" + i] + "cost"];
               _root.buyscreen.infobox.info.gotoAndStop(this["tower" + i]);
               _root.buyscreen.infobox.upgrades.gotoAndStop(2);
               if(_global.money >= _global["twr" + this["tower" + i] + "cost"])
               {
                  _root.buyscreen.infobox.buybutton.gotoAndStop(1);
               }
               else
               {
                  _root.buyscreen.infobox.buybutton.gotoAndStop(3);
               }
            }
         }
      }
      else
      {
         this.buyscreen["button" + i].ts = 100;
         if(!(_global.gunset == false and hit == 0))
         {
         }
      }
      this.buyscreen["button" + i].scalespeed += (this.buyscreen["button" + i].ts - this.buyscreen["button" + i].scale) * this.buyscreen["button" + i].speed;
      this.buyscreen["button" + i].scale += this.buyscreen["button" + i].scalespeed;
      this.buyscreen["button" + i].scalespeed *= this.buyscreen["button" + i].decel;
      this.buyscreen["button" + i]._xscale = this.buyscreen["button" + i].scale;
      this.buyscreen["button" + i]._yscale = this.buyscreen["button" + i].scale;
      i++;
   }
   if(_global.selectedgun == "blank")
   {
      if(_global.gunset == false)
      {
         _root.clearinfo();
      }
   }
   if(_root.gunicon.follow == true)
   {
      hit = 0;
      if(_global.octopussy == false)
      {
         Yhit = 18;
         Xhit = 35;
      }
      else
      {
         Yhit = 10;
         Xhit = 35;
      }
      i = 0;
      while(i < _global.twrslots)
      {
         if(Math.abs(_root._xmouse - _root["twrslot" + i]._x) < Xhit and Math.abs(_root._ymouse + 30 - _root["twrslot" + i]._y) < Yhit and _root.gunicon.hasgun == false)
         {
            _root["twrslot" + i].blink = true;
            hit = 1;
         }
         else
         {
            _root["twrslot" + i].blink = false;
            _root.gunicon.blink = false;
         }
         i++;
      }
      if(hit == 1)
      {
         _root.gunicon.blink = true;
      }
      else
      {
         _root.gunicon.blink = false;
      }
   }
   i = 0;
   while(i < _global.twrslots)
   {
      if(_global.octopussy == false)
      {
         Yhit = 18;
         Xhit = 35;
      }
      else
      {
         Yhit = 10;
         Xhit = 35;
      }
      if(Math.abs(_root._xmouse - _root["twrslot" + i]._x) < Xhit and Math.abs(_root._ymouse - _root["twrslot" + i]._y) < Yhit and _root["twrslot" + i]._currentframe != 1 and _root.gunicon.follow == false and _global.gametype != 4)
      {
         _root["twrslot" + i]._xscale = _root["twrslot" + i].scaleORIG + 7;
         _root["twrslot" + i]._yscale = _root["twrslot" + i].scaleORIG + 7;
         if(_global.mousedown == true)
         {
            twrselection = true;
            twr = _global["twrslot" + i + "weapon"];
            gun = twr;
            _root.buyscreen.infobox.title.gotoAndStop(twr);
            _root.buyscreen.infobox.gunicon.gotoAndStop(twr);
            _root.buyscreen.infobox.cost = "$" + _global["twr" + twr + "cost"];
            _root.buyscreen.infobox.upgrades.gotoAndStop(1);
            _root.buyscreen.infobox.info.gotoAndStop("blank");
            _root.buyscreen.infobox.buybutton.gotoAndStop("sell");
            selectedtwr = "twrslot" + i;
            _global.selectedgun = twr;
            _global.selectedtwr = i;
            _global.upgradecheck(twr,"tower",i);
            _root["twrslot" + i]._xscale = _root["twrslot" + i].scaleORIG - 5;
            _root["twrslot" + i]._yscale = _root["twrslot" + i].scaleORIG - 5;
         }
      }
      else
      {
         _root["twrslot" + i]._xscale = _root["twrslot" + i].scaleORIG;
         _root["twrslot" + i]._yscale = _root["twrslot" + i].scaleORIG;
      }
      i++;
   }
   if(_root.buyscreen.infobox.upgrades._currentframe == 1)
   {
      overupgrade = false;
      if(twrselection == false)
      {
         u = 1;
         while(u < 4)
         {
            if(_global[gun + _global[gun + "UP" + u]] < _global[gun + _global[gun + "UP" + u] + "MAX"] - 0.0001)
            {
               if(_global.money >= _global[gun + "UP" + u + "cost"])
               {
                  if(_root.buyscreen.infobox.upgrades["bar" + u].hitTest(_root._xmouse,_root._ymouse,true))
                  {
                     overupgrade = true;
                     if(_root.buyscreen.infobox.upgrades.down == 0)
                     {
                        _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 100;
                     }
                     else
                     {
                        _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 50;
                     }
                     _global.u = u;
                  }
                  else
                  {
                     _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 70;
                  }
               }
               else
               {
                  _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 30;
               }
            }
            u++;
         }
      }
      else
      {
         u = 1;
         while(u < 4)
         {
            if(_root[selectedtwr].tower[_global[gun + "UP" + u]] < _global[gun + _global[gun + "UP" + u] + "MAX"] - 0.0001)
            {
               if(_global.money >= _root[selectedtwr].tower["UP" + u + "cost"])
               {
                  if(_root.buyscreen.infobox.upgrades["bar" + u].hitTest(_root._xmouse,_root._ymouse,true))
                  {
                     overupgrade = true;
                     if(_root.buyscreen.infobox.upgrades.down == 0)
                     {
                        _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 100;
                     }
                     else
                     {
                        _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 50;
                     }
                     _global.u = u;
                  }
                  else
                  {
                     _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 70;
                  }
               }
               else
               {
                  _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 30;
               }
            }
            u++;
         }
      }
   }
   i = 13;
   while(i < 15)
   {
      if(Math.abs(_root._xmouse - (this.buyscreen["button" + i]._x + this.buyscreen._y)) < this.buyscreen["button" + i]._width / 2 and Math.abs(_root._ymouse - (this.buyscreen["button" + i]._y + this.buyscreen._y)) < this.buyscreen["button" + i]._height / 2 and this["weapon" + i] != "blank")
      {
         if(_root.gunicon.follow == true)
         {
            if(_root.gunicon.weapon != this.buyscreen["button" + i].weapon)
            {
               if(!(_root.gunicon.weapon == _global.gun1 and _global.gun2 == "blank"))
               {
                  this.buyscreen["button" + i]._alpha = 60;
               }
            }
         }
         else if(this.buyscreen["button" + i].down == 1 and _global.gun1 != "blank" and _global.gun2 != "blank")
         {
            _global.selectedgun = this.buyscreen["button" + i].weapon;
            _root.buyscreen.infobox.cost = "";
            _root.buyscreen.infobox.buybutton.gotoAndStop(2);
            if(_root.gunicon.follow == false)
            {
               _root.gunicon.follow = true;
               _root.gunicon.hasgun = true;
               _root.gunicon._alpha = 0;
               _root.gunicon.origX = _root._xmouse;
               _root.gunicon.origY = _root._ymouse;
               _root.gunicon.gotoAndStop(this.buyscreen["button" + i].weapon);
               _root.gunicon.weapon = this.buyscreen["button" + i].weapon;
            }
         }
      }
      else
      {
         this.buyscreen["button" + i]._alpha = 100;
      }
      i++;
   }
};
this.onMouseUp = function()
{
   _global.mousedown = false;
   if(_global.gunset == true)
   {
      if(Math.abs(_root._xmouse - (this.buyscreen.button13._x + this.buyscreen._y)) < this.buyscreen.button13._width * 0.5 and Math.abs(_root._ymouse - (this.buyscreen.button13._y + this.buyscreen._y)) < this.buyscreen.button13._height * 0.5)
      {
         if(_root.gunicon.follow == true)
         {
            if(_root.gunicon.weapon == _global.gun2)
            {
               this.buyscreen.button14.gunicon.gotoAndStop(_global.gun1);
               this.buyscreen.button14.weapon = _global.gun1;
               _global.gun2 = _global.gun1;
               _global.ammo2 = _global[_global.gun1 + "maxammo"];
            }
            _root.select.start();
            this.buyscreen.button13.gunicon.gotoAndStop(_root.gunicon.weapon);
            this.buyscreen.button13.weapon = _root.gunicon.weapon;
            _global.gun1 = _root.gunicon.weapon;
            _global.gun = _global.gun1;
            _global.giveammo(_global[_global.gun + "maxammo"]);
         }
      }
      if(Math.abs(_root._xmouse - (this.buyscreen.button14._x + this.buyscreen._y)) < this.buyscreen.button14._width * 0.6 and Math.abs(_root._ymouse - (this.buyscreen.button14._y + this.buyscreen._y)) < this.buyscreen.button13._height * 0.45)
      {
         if(_root.gunicon.follow == true)
         {
            if(!(_root.gunicon.weapon == _global.gun1 and _global.gun2 == "blank"))
            {
               if(_root.gunicon.weapon == _global.gun1)
               {
                  this.buyscreen.button13.gunicon.gotoAndStop(_global.gun2);
                  this.buyscreen.button13.weapon = _global.gun2;
                  _global.gun1 = _global.gun2;
                  _global.gun = _global.gun2;
                  _global.giveammo(_global[_global.gun + "maxammo"]);
               }
               _root.select.start();
               this.buyscreen.button14.gunicon.gotoAndStop(_root.gunicon.weapon);
               this.buyscreen.button14.weapon = _root.gunicon.weapon;
               _global.gun2 = _root.gunicon.weapon;
               _global.ammo2 = _global[_global.gun2 + "maxammo"];
            }
         }
      }
      this.buyscreen.button13._alpha = 100;
      this.buyscreen.button14._alpha = 100;
   }
   else if(_root.gunicon.follow == true and _root.gunicon.hasgun == false)
   {
      if(_global.octopussy == false)
      {
         Yhit = 18;
         Xhit = 35;
      }
      else
      {
         Yhit = 10;
         Xhit = 35;
      }
      i = 0;
      while(i < _global.twrslots)
      {
         if(Math.abs(_root._xmouse - _root["twrslot" + i]._x) < Xhit and Math.abs(_root._ymouse + 30 - _root["twrslot" + i]._y) < Yhit)
         {
            if(_global["twrslot" + i + "weapon"] == "blank" or _global["twrslot" + i + "weapon"] == undefined)
            {
               twr = _root.gunicon.weapon;
               _global.givemoney(- _global["twr" + twr + "cost"]);
               _root["twrslot" + i + "costs"] = _global["twr" + twr + "cost"];
               _root["twrslot" + i].gotoAndStop(1);
               _root["twrslot" + i].gotoAndStop(twr);
               _global["twrslot" + i + "weapon"] = twr;
               _root.buyscreen.infobox.info.gotoAndStop("blank");
               _root.buyscreen.infobox.title.gotoAndStop(twr);
               _root.buyscreen.infobox.gunicon.gotoAndStop(twr);
               _root.buyscreen.infobox.cost = "$" + _global["twr" + twr + "cost"];
               _root.buyscreen.infobox.upgrades.gotoAndStop(1);
               _root.buyscreen.infobox.buybutton.gotoAndStop("sell");
               _root.gunbuy.start();
               _root.helpbox.Ty = -150;
               selectedtwr = "twrslot" + i;
               _global.selectedtwr = i;
               gun = twr;
               _global.settwrcosts(i);
               u = 1;
               while(u < 4)
               {
                  if(_global[gun + "UP" + u] == "na")
                  {
                     _root.buyscreen.infobox.upgrades["bar" + u].bar._alpha = 0;
                     _root.buyscreen.infobox.upgrades["bar" + u].text.text = "";
                     _root.buyscreen.infobox.upgrades["bar" + u].cost = "";
                     _root.buyscreen.infobox.upgrades["bar" + u].amt = "";
                  }
                  else
                  {
                     _root.buyscreen.infobox.upgrades["bar" + u]._alpha = 100;
                     _root.buyscreen.infobox.upgrades["bar" + u].text.text = _global[gun + "UP" + u + "name"];
                     _root.buyscreen.infobox.upgrades["bar" + u].cost = "$" + _root[selectedtwr].tower["UP" + u + "cost"];
                     min = _global[gun + _global[gun + "UP" + u] + "ORIG"];
                     max = _global[gun + _global[gun + "UP" + u] + "MAX"] - min;
                     _root.buyscreen.infobox.upgrades["bar" + u].amt = min;
                     amt = min;
                     _root.buyscreen.infobox.upgrades["bar" + u].bar.bar._xscale = 0;
                  }
                  u++;
               }
               _global.buttoncheck();
            }
            else
            {
               _root.beep.start();
               placefailed = true;
            }
         }
         i++;
      }
   }
   if(placefailed != true)
   {
      _root.gunicon.follow = false;
   }
   placefailed = false;
};
this.onMouseDown = function()
{
   _global.mousedown = true;
   if(overupgrade == true and _global.covered == false)
   {
      _global.buyupgrade(_global.u,_global.selectedgun);
   }
};
_global.clearinfo();
twrselection = false;
gun = _global.gun1;
this.buyscreen["button" + i].ts = 160;
_global.selectedgun = gun;
_root.buyscreen.infobox.title.gotoAndStop(gun);
_root.buyscreen.infobox.gunicon.gotoAndStop(gun);
_root.buyscreen.infobox.info.gotoAndStop("blank");
_root.buyscreen.infobox.cost = "";
_root.buyscreen.infobox.buybutton.gotoAndStop(2);
_root.buyscreen.infobox.upgrades.gotoAndStop(1);
_global.upgradecheck(gun,"gun");
