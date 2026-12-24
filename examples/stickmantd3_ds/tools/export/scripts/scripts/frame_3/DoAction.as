var myMenu_cm = new ContextMenu();
myMenu_cm.builtInItems.zoom = true;
myMenu_cm.builtInItems.quality = true;
myMenu_cm.builtInItems.print = false;
myMenu_cm.builtInItems.save = false;
myMenu_cm.builtInItems.loop = false;
myMenu_cm.builtInItems.play = false;
myMenu_cm.builtInItems.rewind = false;
myMenu_cm.builtInItems.forward_back = false;
_root.menu = myMenu_cm;
var reloadSTART = new Sound();
reloadSTART.attachSound("reloadSTART");
var reloadFINISH = new Sound();
reloadFINISH.attachSound("reloadFINISH");
var fist = new Sound();
fist.attachSound("fist");
var beep = new Sound();
beep.attachSound("beep");
var gunbuy = new Sound();
gunbuy.attachSound("gunbuy");
var buyshit = new Sound();
buyshit.attachSound("buyshit");
var select = new Sound();
select.attachSound("select");
var clang = new Sound();
clang.attachSound("clang");
var jeepfire = new Sound();
jeepfire.attachSound("jeepfire");
var gunsound = new Sound();
gunsound.attachSound("gunsound");
var missilefire = new Sound();
missilefire.attachSound("missilefire");
var tankshot = new Sound();
tankshot.attachSound("tankshot");
var mushroomsound = new Sound();
mushroomsound.attachSound("mushroom");
var zap = new Sound();
zap.attachSound("zap");
var satfire = new Sound();
satfire.attachSound("satfire");
var claps = new Sound();
claps.attachSound("claps");
var lasersound = new Sound();
lasersound.attachSound("lasersound");
var jeepgo = new Sound();
jeepgo.attachSound("jeepgo");
var pistol = new Sound();
pistol.attachSound("pistol");
var uzi = new Sound();
uzi.attachSound("uzi");
var para = new Sound();
para.attachSound("para");
var scar = new Sound();
scar.attachSound("pistol");
var gren = new Sound();
gren.attachSound("gren");
var grenblow = new Sound();
grenblow.attachSound("grenblow");
var explosion = new Sound();
explosion.attachSound("explosion");
var grenboom = new Sound();
grenboom.attachSound("grenboom");
var shotgun = new Sound();
shotgun.attachSound("shotgun");
var shotgunreload = new Sound();
shotgunreload.attachSound("shotgunreload");
var dao12 = new Sound();
dao12.attachSound("dao12");
var quaker = new Sound();
quaker.attachSound("quaker");
var menuUp = new Sound();
menuUp.attachSound("menuUp");
var menuDown = new Sound();
menuDown.attachSound("menuDown");
_root.createEmptyMovieClip("chainsound",-98495);
_root.redicle.removeMovieClip();
_root.redicle.unloadMovie();
var chainsawGo = new Sound(_root.chainsound);
chainsawGo.attachSound("chainsawGo");
var chainsawStart = new Sound(_root.chainsound);
chainsawStart.attachSound("chainsawStart");
var chainsawFinish = new Sound(_root.chainsound);
chainsawFinish.attachSound("chainsawFinish");
chainsawGo.onSoundComplete = function()
{
   _root.chainsawGo.start();
};
chainsawStart.onSoundComplete = function()
{
   _root.chainsawGo.start();
};
var ministart = new Sound();
ministart.attachSound("ministart");
var minigun = new Sound();
minigun.attachSound("minigun");
var minireload = new Sound();
minireload.attachSound("minireload");
var minireloadSTART = new Sound();
minireloadSTART.attachSound("minireloadSTART");
var minireloadFINISH = new Sound();
minireloadFINISH.attachSound("minireloadFINISH");
Color.prototype.setTint = function(r, g, b, amount)
{
   var _loc4_ = 100 - amount;
   var _loc2_ = new Object();
   _loc2_.ra = _loc2_.ga = _loc2_.ba = _loc4_;
   var _loc3_ = amount / 100;
   _loc2_.rb = r * _loc3_;
   _loc2_.gb = g * _loc3_;
   _loc2_.bb = b * _loc3_;
   this.setTransform(_loc2_);
};
var G = new Array();
_global.earnedmoney = 0;
_global.gametype = 1;
_global.blitz = true;
_root.ground.gotoAndStop(1);
_root.wall2.gotoAndStop(1);
_root.mainmenu._y = 200;
_global.fisty = false;
_global.reloadprog1 = 0;
_global.reloadprog2 = 0;
_global.octopussy = false;
_global.makeoctopussy();
_global.startat = false;
_global.infiniteday = false;
_global.blitz = false;
_global.sandboxmoney = false;
_global.sandboxgodmode = false;
_global.diffdmg = 1;
_global.diffmoney = 1;
_root.fisty._x = 999999;
_root.fisty.removeMovieClip();
_root.fisty.unloadMovie();
_global.day = 1;
_global.money = 0;
_global.day = 2;
_global.money = 1400;
_global.shieldmod = 1;
_global.walllvl = 1;
_global.wallmax = 6;
_global.wallcost = 800;
_global.pausing = 0;
_global.umod = 1.2;
_global.maxhealth = _global.walllvl * 100;
_global.health = _global.maxhealth;
_global.resetguns();
_global.sworddmg = 1;
_global.swordmaxhealth = 2;
_global.swordmoney = 20;
_global.spartandmg = 5;
_global.spartanmaxhealth = 35;
_global.gunnerdmg = 2;
_global.gunnermaxhealth = 4;
_global.gunnermoney = 50;
_global.jeepdmg = 2;
_global.jeepmaxhealth = 12;
_global.jeepmoney = 100;
_global.termdmg = 1;
_global.termgundmg = 4;
_global.termmaxhealth = 55;
_global.termmoney = 130;
_global.tankdmg = 30;
_global.tankmaxhealth = 220;
_global.tankmoney = 180;
_global.truckdmg = 100;
_global.truckboomdmg = 1;
_global.truckboomrad = 40;
_global.truckmaxhealth = 6;
_global.truckmoney = 150;
_global.jetdmg = 4;
_global.jetmaxhealth = 10;
_global.jetmoney = 60;
_global.apachedmg = 10;
_global.apachemaxhealth = 30;
_global.apachemoney = 100;
_global.mechgundmg = 15;
_global.mechmissiledmg = 10;
_global.mechmissilerad = 10;
_global.mechmoney = 1000;
_global.mechmaxhealth = 400;
_global.enemynum = 10;
_global.enemy0 = "sword";
_global.enemy1 = "gunner";
_global.enemy2 = "jeep";
_global.enemy3 = "term";
_global.enemy4 = "jet";
_global.enemy5 = "apache";
_global.enemy6 = "tank";
_global.enemy7 = "mech";
_global.enemy8 = "plane";
_global.enemy9 = "truck";
_global.setguys = function()
{
   _global.swordmax = 60;
   _global.gunnermax = 35;
   _global.jeepmax = 6;
   _global.termmax = 20;
   _global.jetmax = 15;
   _global.truckmax = 1;
   _global.tankmax = 10;
   _global.apachemax = 8;
   _global.planemax = 1;
   _global.mechmax = 20;
   _global.swordnum = Math.round(_global.day * 3) + 4;
   _global.gunnernum = Math.round(_global.day * 1) - 5;
   _global.jeepnum = Math.round(_global.day * 0.5) - 4;
   _global.termnum = Math.round(_global.day * 0.5) - 9;
   _global.jetnum = Math.round(_global.day * 1) - 15;
   _global.tanknum = Math.round(_global.day * 0.5) - 13;
   _global.apachenum = Math.round(_global.day * 0.5) - 14;
   _global.mechnum = Math.round(_global.day * 0.5) - 17;
   _global.planenum = 0;
   _global.trucknum = 0;
   if(_global.day > 16)
   {
      _global.truckdepth = -16380;
      _global.trucknum = 1;
      _global.truckfreq = 2800 / (_global.day - 15);
      if(_global.truckfreq < 500)
      {
         _global.truckfreq = 500;
      }
   }
   j = 0;
   while(j < _global.enemynum)
   {
      if(_global[_global["enemy" + j] + "num"] > _global[_global["enemy" + j] + "max"])
      {
         _global[_global["enemy" + j] + "num"] = _global[_global["enemy" + j] + "max"];
      }
      j++;
   }
};
_global.twrnum = 0;
_global.twrmissilecost = 6000;
_global.missiledmgORIG = 0.8;
_global.missiledmgMAX = 2;
_global.missileburstnumORIG = 3;
_global.missileburstnumMAX = 7;
_global.missileradORIG = 50;
_global.missilefireintORIG = 40;
_global.missilefireintMAX = 140;
_global.missileUP1name = "Missiles";
_global.missileUP2name = "Damage";
_global.missileUP3name = "Fire Rate";
_global.missileUP1 = "burstnum";
_global.missileUP1cost = 3000;
_global.missileUP1inc = 1;
_global.missileUP2 = "dmg";
_global.missileUP2cost = 2000;
_global.missileUP2inc = 0.2;
_global.missileUP3 = "fireint";
_global.missileUP3cost = 1600;
_global.missileUP3inc = 10;
_global.twrteslacost = 4000;
_global.teslawaitORIG = 60;
_global.teslawaitMAX = 90;
_global.teslaradORIG = 90;
_global.teslaradMAX = 170;
_global.tesladmgORIG = 2;
_global.tesladmgMAX = 10;
_global.teslaUP1name = "Damage";
_global.teslaUP2name = "Range";
_global.teslaUP3name = "Fire Rate";
_global.teslaUP1 = "dmg";
_global.teslaUP1cost = 2000;
_global.teslaUP1inc = 2;
_global.teslaUP2 = "rad";
_global.teslaUP2cost = 2000;
_global.teslaUP2inc = 10;
_global.teslaUP3 = "wait";
_global.teslaUP3cost = 2000;
_global.teslaUP3inc = 5;
_global.twrfancost = 2000;
_global.fanamtORIG = 0.04;
_global.fanamtMAX = 0.08;
_global.fanradORIG = 100;
_global.fanradMAX = 130;
_global.fandmgORIG = 2;
_global.fandmgMAX = 8;
_global.fanUP1name = "Slow";
_global.fanUP2name = "Range";
_global.fanUP3name = "";
_global.fanUP1 = "amt";
_global.fanUP1cost = 700;
_global.fanUP1inc = 0.01;
_global.fanUP2 = "rad";
_global.fanUP2cost = 1000;
_global.fanUP2inc = 5;
_global.fanUP3 = "na";
_global.fanUP3cost = "";
_global.fanUP3inc = "";
_global.twrquakecost = 2000;
_global.quakewaitORIG = 0;
_global.quakewaitMAX = 140;
_global.quakeUP1name = "Fire Rate";
_global.quakeUP1 = "wait";
_global.quakeUP1cost = 500;
_global.quakeUP1inc = 20;
_global.quakeUP2 = "na";
_global.quakeUP3 = "na";
_global.twrshieldcost = 3000;
_global.shieldamtORIG = 20;
_global.shieldamtMAX = 60;
_global.shieldUP1name = "Shield";
_global.shieldUP1 = "amt";
_global.shieldUP1cost = 1000;
_global.shieldUP1inc = 5;
_global.shieldUP2 = "na";
_global.shieldUP3 = "na";
_global.twrlasercost = 8000;
_global.laserfirewaitORIG = 85;
_global.laserfirewaitMAX = 175;
_global.laserradORIG = 100;
_global.laserradMAX = 160;
_global.laserdmgORIG = 9;
_global.laserdmgMAX = 34;
_global.laserUP1name = "Damage";
_global.laserUP2name = "Fire Rate";
_global.laserUP1 = "dmg";
_global.laserUP1cost = 5000;
_global.laserUP1inc = 5;
_global.laserUP2 = "firewait";
_global.laserUP2cost = 2000;
_global.laserUP2inc = 10;
_global.laserUP3 = "na";
_global.twrflamefagcost = 5000;
_global.flamefagdmgtoORIG = 0;
_global.flamefagdmgtoMAX = 5;
_global.flamefagradORIG = 50;
_global.flamefagradMAX = 70;
_global.flamefagdmgORIG = 0.04;
_global.flamefagdmgMAX = 0.14;
_global.flamefagUP1name = "Damage";
_global.flamefagUP2name = "Range";
_global.flamefagUP3name = "Fire Rate";
_global.flamefagUP1 = "dmg";
_global.flamefagUP1cost = 1500;
_global.flamefagUP1inc = 0.02;
_global.flamefagUP2 = "rad";
_global.flamefagUP2cost = 1200;
_global.flamefagUP2inc = 5;
_global.flamefagUP3 = "dmgto";
_global.flamefagUP3cost = 2000;
_global.flamefagUP3inc = 1;
_global.settwrcosts = function(i)
{
   j = 1;
   while(j < 4)
   {
      _root["twrslot" + i].tower["UP" + j + "cost"] = _global[_global["twrslot" + i + "weapon"] + "UP" + j + "cost"];
      j++;
   }
};
i = 0;
while(i < _global.twrslots)
{
   _global["twrslot" + i + "weapon"] = "blank";
   _global["twrslot" + i + "costs"] = 0;
   _root["twrslot" + i].gotoAndStop(1);
   i++;
}
_global.sandboxing = false;
_global.gunmen = 0;
_global.gunmandmg = 2;
_global.gunmanfirenum = 0;
_global.gunmancostinc = 50;
_global.gunmancost = 200 + _global.gunmen * _global.gunmancostinc;
_global.gunmanbaseint = 140;
_global.gunmaninc = 0.915;
_global.repairmen = 0;
_global.repairmancostinc = 300;
_global.repairmancost = 500 + _global.repairmen * _global.repairmancostinc;
_global.repairmanfirenum = 0;
_global.repairmanbaseint = 90;
_global.repairmaninc = 0.7;
_global.repairmanbuff = 0.1;
_global.houserepaircost = 100;
_global.houserepairamt = 50;
_global.twrteslanum = 0;
_global.twrmissilenum = 0;
_global.twrquakenum = 0;
_global.twrlasernum = 0;
_global.twrshieldnum = 0;
_global.ammo1 = _global[_global.gun1 + "maxammo"];
_global.ammo2 = _global[_global.gun2 + "maxammo"];
_global.ammo = _global.ammo1;
_global.dead = false;
_global.daygo = false;
_global.pnum = 0;
_global.bitgrav = 0.2;
_global.bloodfade = 180;
_global.sunstart = 2.08;
_global.sunend = 4.205;
_global.shakin = false;
_global.shake = 0;
var M = new Array();
M[32] = 83;
M[42] = 69;
M[49] = 68;
M[63] = 75;
M[82] = 68;
M[90] = 75;
M[109] = 68;
M[120] = 75;
M[174] = 75;
M[182] = 76;
M[193] = 80;
M[200] = 222;
M[200] = 186;
M[212] = 75;
M[220] = 76;
M[234] = 186;
M[251] = 75;
M[258] = 76;
M[278] = 75;
M[337] = 83;
M[348] = 69;
M[355] = 68;
M[369] = 75;
M[386] = 68;
M[392] = 75;
M[410] = 68;
M[419] = 75;
M[485] = 72;
M[495] = 71;
M[504] = 84;
M[514] = 72;
M[523] = 75;
M[534] = 186;
M[551] = 76;
M[558] = 75;
M[570] = 72;
M[579] = 76;
M[638] = 83;
M[649] = 69;
M[655] = 68;
M[667] = 75;
M[685] = 68;
M[693] = 75;
M[710] = 68;
M[722] = 75;
M[775] = 75;
M[783] = 76;
M[794] = 80;
M[800] = 186;
M[812] = 75;
M[818] = 76;
M[825] = 186;
M[844] = 75;
M[849] = 76;
M[866] = 75;
M[916] = 75;
M[924] = 76;
M[935] = 80;
M[941] = 186;
M[953] = 75;
M[959] = 76;
M[972] = 186;
M[991] = 75;
M[998] = 76;
M[1005] = 75;
M[1014] = 186;
M[1025] = 75;
M[1030] = 76;
M[1042] = 186;
M[1061] = 75;
M[1066] = 76;
M[1078] = 75;
M[1085] = 186;
M[1097] = 75;
M[1102] = 76;
M[1114] = 186;
M[1132] = 75;
M[1138] = 76;
M[1155] = 75;
M[1175] = 71;
M[1195] = 65;
_global.Mlast = 1195;
_global.notenum = 0;
i = 0;
while(i < _global.Mlast + 1)
{
   if(M[i] > 0)
   {
      _global.notenum++;
   }
   i++;
}
var piano65 = new Sound();
piano65.attachSound("piano0");
M["65code"] = 0;
var piano87 = new Sound();
piano87.attachSound("piano1");
M["87code"] = 1;
var piano83 = new Sound();
piano83.attachSound("piano2");
M["83code"] = 2;
var piano69 = new Sound();
piano69.attachSound("piano3");
M["69code"] = 3;
var piano68 = new Sound();
piano68.attachSound("piano4");
M["68code"] = 4;
var piano70 = new Sound();
piano70.attachSound("piano5");
M["70code"] = 5;
var piano84 = new Sound();
piano84.attachSound("piano6");
M["84code"] = 6;
var piano71 = new Sound();
piano71.attachSound("piano7");
M["71code"] = 7;
var piano89 = new Sound();
piano89.attachSound("piano8");
M["89code"] = 8;
var piano72 = new Sound();
piano72.attachSound("piano9");
M["72code"] = 9;
var piano85 = new Sound();
piano85.attachSound("piano10");
M["85code"] = 10;
var piano74 = new Sound();
piano74.attachSound("piano11");
M["74code"] = 11;
var piano75 = new Sound();
piano75.attachSound("piano12");
M["75code"] = 12;
var piano79 = new Sound();
piano79.attachSound("piano13");
M["79code"] = 13;
var piano76 = new Sound();
piano76.attachSound("piano14");
M["76code"] = 14;
var piano80 = new Sound();
piano80.attachSound("piano15");
M["80code"] = 15;
var piano186 = new Sound();
piano186.attachSound("piano16");
M["186code"] = 16;
var pianofuckup0 = new Sound();
pianofuckup0.attachSound("pianofuckup0");
var pianofuckup1 = new Sound();
pianofuckup1.attachSound("pianofuckup1");
var pianofuckup2 = new Sound();
pianofuckup2.attachSound("pianofuckup2");
var pianofuckup3 = new Sound();
pianofuckup3.attachSound("pianofuckup3");
_root.fuckup = function()
{
   _root["pianofuckup" + random(4)].start();
   _global.dmghouse(10);
};
stopsounds = function()
{
   piano65.stop();
   piano87.stop();
   piano83.stop();
   piano69.stop();
   piano68.stop();
   piano70.stop();
   piano84.stop();
   piano71.stop();
   piano89.stop();
   piano72.stop();
   piano85.stop();
   piano74.stop();
   piano75.stop();
   piano79.stop();
   piano76.stop();
   piano80.stop();
   piano186.stop();
};
var Mtimer = 0;
_global.shotsfired = 0;
_global.shotshit = 0;
_global.swordskilled = 0;
Color.prototype.setTint = function(r, g, b, amount)
{
   var _loc4_ = 100 - amount;
   var _loc2_ = new Object();
   _loc2_.ra = _loc2_.ga = _loc2_.ba = _loc4_;
   var _loc3_ = amount / 100;
   _loc2_.rb = r * _loc3_;
   _loc2_.gb = g * _loc3_;
   _loc2_.bb = b * _loc3_;
   this.setTransform(_loc2_);
};
_global.givehelp = function(help)
{
   _root.helpbox.Ty = 0;
   _root.helpbox.text.gotoAndStop(help);
   _root.menuUp.start();
};
_global.pausegame = function()
{
   _global.daygo = false;
   _global.pausing = 1;
   _root.attachMovie("pause","pausescreen",98478234);
   _root.birds.stop();
   j = 0;
   while(j < _global.enemynum)
   {
      itype = _global["enemy" + j];
      i = 0;
      while(i < _global[itype + "num"])
      {
         _root[itype + i].man.stop();
         i++;
      }
      j++;
   }
   Mouse.show();
   _root._y = 0;
   _root._x = 0;
   _root.fisty.stop();
};
_global.unpausegame = function()
{
   _global.daygo = true;
   _global.pausing = 0;
   _root.pausescreen.removeMovieClip();
   _root.birds.start(Math.random() * 10);
   j = 0;
   while(j < _global.enemynum)
   {
      itype = _global["enemy" + j];
      i = 0;
      while(i < _global[itype + "num"])
      {
         if(itype == "jeep")
         {
            if(_root[itype + i].man._currentframe < 71)
            {
               _root[itype + i].man.play();
            }
         }
         else
         {
            _root[itype + i].man.play();
         }
         i++;
      }
      j++;
   }
   Mouse.hide();
   _root.fisty.play();
};
_global.dmghouse = function(amt)
{
   amt *= _global.shieldmod;
   if(_global.dead == false)
   {
      if(_global.godmode == false and _global.sandboxgodmode == false)
      {
         _global.health -= amt;
         _global.dmgtaken += amt;
      }
      if(_global.health < 1)
      {
         _global.health = 0;
         _global.score = _global.zminutes * 60 + _global.zseconds;
         _global.scoretype = "seconds";
         if(_global.gametype == 4 and _global.zminutes * 60 + _global.zseconds >= _global.ztarget)
         {
            _global.youwin();
         }
         else
         {
            _root.attachMovie("youdead","youdead1",_root.getNextHighestDepth() + 99999999);
            _root.youdead1._x = 325;
            _root.youdead1._y = 80;
         }
         _global.dead = true;
         i = 0;
         while(i < _global.gunnernum)
         {
            _root["gunner" + i].man.gotoAndPlay(140 + random(35));
            _root["gunner" + i].action = "idle";
            i++;
         }
      }
      if(_global.health > _global.maxhealth)
      {
         _global.health = _global.maxhealth;
      }
   }
   _root.healthbar.bar._xscale = _global.health / _global.maxhealth * 100;
   _root.healthbar.numbers.numbers = Math.round(_global.health) + "/" + _global.maxhealth;
};
_global.rephouse = function(amt)
{
   if(_global.dead == false)
   {
      if(_global.godmode == false and _global.sandboxgodmode == false)
      {
         _global.health -= amt;
         _global.dmgtaken += amt;
      }
      if(_global.health < 1)
      {
         _global.health = 0;
         if(_global.gametype == 4 and _global.zminutes * 60 + _global.zseconds >= _global.ztarget)
         {
            _global.youwin();
            _global.score = _global.zminutes * 60 + _global.zseconds;
            _global.scoretype = "seconds";
         }
         else
         {
            _root.attachMovie("youdead","youdead1",_root.getNextHighestDepth() + 99999999);
            _root.youdead1._x = 325;
            _root.youdead1._y = 80;
         }
         _global.dead = true;
         i = 0;
         while(i < _global.gunnernum)
         {
            _root["gunner" + i].man.gotoAndPlay(140 + random(35));
            _root["gunner" + i].action = "idle";
            i++;
         }
      }
      if(_global.health > _global.maxhealth)
      {
         _global.health = _global.maxhealth;
      }
   }
   _root.healthbar.bar._xscale = _global.health / _global.maxhealth * 100;
   _root.healthbar.numbers.numbers = Math.round(_global.health) + "/" + _global.maxhealth;
};
_global.givemoney = function(amt)
{
   if(_global.godmoney == true or _global.sandboxmoney == true)
   {
      _global.money = 999999;
   }
   else
   {
      _global.money += amt;
   }
   _root.money.numbers = "$" + _global.money;
   if(_global.daygo == true)
   {
      _global.earnedmoney += amt;
   }
};
_global.giveammo = function(amt)
{
   if(_global.dead == false)
   {
      _global["ammo" + _global.gunout] = amt;
   }
   else
   {
      _global["ammo" + _global.gunout] = _global[_global.gun + "maxammo"];
   }
   if(_global.godammo == true)
   {
      _global["ammo" + _global.gunout] = _global[_global.gun + "maxammo"];
   }
   if(_global["ammo" + _global.gunout] < 0)
   {
      _global["ammo" + _global.gunout] = 0;
   }
   _root.ammobar.bar._xscale = _global["ammo" + _global.gunout] / _global[_global.gun + "maxammo"] * 100;
   _root.ammobar.numbers.numbers = _global["ammo" + _global.gunout] + "/" + _global[_global.gun + "maxammo"];
};
_global.reload = function()
{
   _global.autofiring = false;
   _root.redicle.Trot = 0;
   if(_global.gun != "chainsaw")
   {
      _global.reloadprog = _global["reloadprog" + _global.gunout];
      if(_global.gun != "shotgun" and _global.gun != "quaker")
      {
         _root.ammobar.bar._xscale = 0;
         if(_global.gun == "minigun")
         {
            _root.minireloadSTART.start();
         }
         else
         {
            _root.reloadSTART.start();
         }
      }
      else
      {
         _global[_global.gun + "reloadnum"] = _global[_global.gun + "reloadbuff"];
      }
      _global.reloading = true;
   }
};
_global.makeoctopussy = function()
{
   if(_global.octopussy == false and _global.godoctopussy == false)
   {
      i = 3;
      while(i < 8)
      {
         _root["twrslot" + i].gotoAndStop("zombie");
         _global["twrslot" + i + "weapon"] = "blank";
         i++;
      }
      _global.twrslots = 3;
   }
   else
   {
      i = 3;
      while(i < 8)
      {
         _root["twrslot" + i].gotoAndStop(1);
         _global["twrslot" + i + "weapon"] = "blank";
         i++;
      }
      _global.twrslots = 7;
   }
};
_global.makeoctopussy();
_global.skypos = function()
{
   sunrat = Math.abs((_global.sunpos - _global.sunstart) * (100 / (_global.sunstart - _global.sunend)));
   if(sunrat > 100)
   {
      sunrat = 100;
   }
   if(sunrat > 70)
   {
      c = new Color(_root.bkg.sun);
      c.setTint(255,21,45,1.3 * (sunrat - 70));
   }
   if(sunrat < 30)
   {
      c = new Color(_root.bkg.sun);
      c.setTint(255,160,0,1.3 * (30 - sunrat));
   }
   _root.bkg.sky._y = -300 + sunrat * 3.4;
};
_global.youwin = function()
{
   Mouse.show();
   _root.birds.stop();
   _root.stopAllSounds();
   _root.claps.start();
   _root.attachMovie("youwin","youwin",_root.getNextHighestDepth());
   youwin._x = 0;
   youwin._y = 0;
   j = 0;
   while(j < _global.enemynum)
   {
      itype = _global["enemy" + j];
      i = 0;
      while(i < _global[itype + "num"])
      {
         _root[itype + i].man.stop();
         i++;
      }
      j++;
   }
   _global.daygo = false;
};
_global.gunmanfire = function()
{
   highX = -30;
   highI = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      itype = _global["enemy" + j];
      i = 0;
      while(i < _global[itype + "num"])
      {
         X = _root[itype + i]._x + (_root.wall._y - _root[itype + i]._y) * 0.5;
         if(X > highX and _root[itype + i].action != "dead")
         {
            highI = i;
            highX = X;
            type = itype;
         }
         i++;
      }
      j++;
   }
   if(_root[type + highI]._x > 5 and _root[type + highI].health > 0)
   {
      _root.gunsound.start();
      _root.house["flash" + random(3)].gotoAndPlay("shoot");
      _global.enemyhit(highI,_global.gunmandmg,type);
      _global.gunmendmgamt += _global.gunmandmg;
      if(type != "tank" and type != "apache" and type != "jeep" and type != "mech")
      {
         if(_root._currentframe != 3)
         {
            _global.puffblooder(_root[type + highI]._x,_root[type + highI]._y);
         }
      }
   }
};
_global.repairmanfix = function()
{
   if(_global.health < _global.maxhealth)
   {
      _global.dmghouse(- _global.repairmen);
      _global.repairamt += 1;
   }
};
_global.enemyhit = function(i, amt, type)
{
   _root[type + i].health -= amt * _global.diffdmg;
   if(_root[type + i].health <= 0)
   {
      if(_global.gametype == 5)
      {
         highest = 0;
         highI = 0;
         j = 0;
         while(j < _global.swordnum)
         {
            if(_root[type + j]._x > highest and _root[type + j].action != "dead")
            {
               highest = _root[type + j]._x;
               highI = j;
            }
            j++;
         }
         if(highI == i)
         {
            _root.stopsounds();
            _root["piano" + _root[type + i].note].start();
            _global.musichits = _global.musichits + 1;
         }
         else
         {
            _root.fuckup();
         }
      }
      if(_root[type + i].action == "walk")
      {
         _root[type + i].man.gotoAndPlay("deadrun");
      }
      else
      {
         _root[type + i].man.gotoAndPlay("dead");
      }
      _root[type + i].action = "dead";
      if(_global.dead == false)
      {
         _global.givemoney(Math.round(_global[type + "money"] * _global.diffmoney));
      }
      if(_global.gametype == 3)
      {
         _global.spartanskilled = _global.spartanskilled + 1;
         _root.spartatext.num = _global.spartanskilled;
         _global.score = _global.spartanskilled;
      }
   }
};
_global.firegrenade = function()
{
   _root.attachMovie("grenade","grenade" + _global.pnum,_global.pnum);
   _global.pnum = _global.pnum + 1;
   _global.giveammo(_global["ammo" + _global.gunout] - 1);
   if(_global["ammo" + _global.gunout] < 1 and _global.gun != "chainsaw")
   {
      _global.reload();
   }
   _global.shotsfired = _global.shotsfired + 1;
   _root.gren.start();
};
_global.firesat = function()
{
   X = _root._xmouse;
   Y = _root._ymouse;
   if(X > 500)
   {
      X = 500;
   }
   if(Y < 220)
   {
      Y = 220;
   }
   _root.attachMovie("satring","satring" + _global.pnum,_global.pnum + 10000);
   _root["satring" + _global.pnum]._x = X;
   _root["satring" + _global.pnum]._y = Y;
   _global.pnum = _global.pnum + 1;
   _global.giveammo(_global["ammo" + _global.gunout] - 1);
   if(_global["ammo" + _global.gunout] < 1 and _global.gun != "chainsaw")
   {
      _global.reload();
   }
   _global.shotsfired = _global.shotsfired + 1;
};
_global.satboomtest = function(X, Y)
{
   h = 0;
   while(h < _global.enemynum)
   {
      htype = _global["enemy" + h];
      if(_global[htype + "num"] > 0 and htype != "truck")
      {
         i = 0;
         while(i < _global[htype + "num"])
         {
            dist = Math.sqrt(Math.pow((X - _root[htype + i]._x) * 0.3,2) + Math.pow(Y - _root[htype + i]._y,2));
            if(dist < _global.satrad and _root[htype + i].action != "dead" and _root[htype + i]._x > 0)
            {
               if(_root[htype + i].health > _global.satdmg)
               {
                  _global.enemyhit(i,_global.satdmg,htype);
               }
               else
               {
                  _root[htype + i].sat = true;
               }
            }
            i++;
         }
      }
      h++;
   }
   _root.satfire.start();
   _global.shakin = true;
   _global.shake = 10;
};
_global.dosat = function(n, type)
{
   _root[n]._rotation += 15;
   _root[n]._xscale -= 3;
   _root[n]._yscale -= 3;
   _root[n].man.stop();
   if(_root[n]._xscale < 3)
   {
      if(_global.gametype == 3)
      {
         _global.spartanskilled = _global.spartanskilled + 1;
         _root.spartatext.num = _global.spartanskilled;
      }
      if(_global.dead == false)
      {
         _global.givemoney(_global[type + "money"]);
      }
      _global[type + "reset"](n);
   }
};
_global.enemyboomhit = function(i, amt, type, X, Y)
{
   _root[type + i].health -= amt;
   if(type == "term")
   {
      if(_root[type + i].action == "walk")
      {
         _root[type + i].man.gotoAndPlay("fall");
      }
   }
   if(type == "gunner" or type == "sword")
   {
      if(_root[type + i].health <= 0 and type != "term")
      {
         if(_global.effects == true)
         {
            pwr = 0.1;
            ran = random(2);
            _root.attachMovie("bitbody" + ran,"bitbody" + ran + _global.pnum,_global.pnum + 10000);
            _root["bitbody" + ran + _global.pnum]._x = _root[type + i]._x;
            _root["bitbody" + ran + _global.pnum]._y = _root[type + i]._y;
            _root["bitbody" + ran + _global.pnum].ground = _root[type + i]._y + 10;
            _root["bitbody" + ran + _global.pnum].xspeed = (_root[type + i]._x - X) * pwr;
            _global.pnum = _global.pnum + 1;
            legran = random(2);
            _root.attachMovie("bitleg" + legran,"bitleg" + legran + _global.pnum,_global.pnum + 10000);
            _root["bitleg" + legran + _global.pnum]._x = _root[type + i]._x;
            _root["bitleg" + legran + _global.pnum]._y = _root[type + i]._y;
            _root["bitleg" + legran + _global.pnum].ground = _root[type + i]._y + 10;
            _root["bitleg" + legran + _global.pnum].xspeed = (_root[type + i]._x - X) * pwr;
            _global.pnum = _global.pnum + 1;
            if(_global.gametype == 3)
            {
               _root.attachMovie("bitspartan","bitspartan" + _global.pnum,_global.pnum + 10000);
               _root["bitspartan" + _global.pnum]._x = _root[type + i]._x;
               _root["bitspartan" + _global.pnum]._y = _root[type + i]._y;
               _root["bitspartan" + _global.pnum].ground = _root[type + i]._y + 10;
               _root["bitspartan" + _global.pnum].xspeed = (_root[type + i]._x - X) * pwr;
               _global.pnum = _global.pnum + 1;
            }
         }
         _root.attachMovie("bitblood","bitblood" + _global.pnum,_global.pnum - 1000);
         _root["bitblood" + _global.pnum]._x = _root[type + i]._x + 2;
         _root["bitblood" + _global.pnum]._y = _root[type + i]._y + 11;
         _global.pnum = _global.pnum + 1;
      }
      if(_root[type + i].action == "walk" or _root[type + i].action == "attack")
      {
         if(_root[type + i]._x > X and _root[type + i].action != "attack")
         {
            _root[type + i].action = "fall";
            _root[type + i].man.gotoAndPlay("fall");
         }
         else
         {
            _root[type + i].man.gotoAndPlay("fallback");
            _root[type + i].action = "fallback";
         }
      }
      if(_root[type + i].health <= 0)
      {
         _root[type + i].action = "dead";
         _root[type + i].man.gotoAndPlay("respawn");
         if(_global.dead == false)
         {
            _global.givemoney(_global[type + "money"]);
         }
         if(_global.gametype == 3)
         {
            _global.spartanskilled = _global.spartanskilled + 1;
            _root.spartatext.num = _global.spartanskilled;
         }
      }
   }
   else if(_root[type + i].health <= 0)
   {
      _root[type + i].action = "dead";
      _root[type + i].man.gotoAndPlay("dead");
      if(_global.dead == false)
      {
         if(_global.gametype != 7 or _root[type + i].badguy != true)
         {
            _global.givemoney(_global[type + "money"]);
            if(_global.gametype == 7)
            {
               i = _global.jeepnum;
               type = "jeep";
               _root.attachMovie(type,type + i,_global.guydepthnum);
               _root[type + i].badguy = true;
               _global.guydepthnum = _global.guydepthnum + 1;
               _global[type + "reset"](type + i);
               _global.jeepnum = _global.jeepnum + 1;
            }
         }
         else
         {
            _root.attachMovie("fistyoops","fistyoops" + _global.pnum,_global.pnum + 94958);
            _root["fistyoops" + _global.pnum]._x = _root[type + i]._x;
            _root["fistyoops" + _global.pnum]._y = _root[type + i]._y;
            _global.pnum = _global.pnum + 1;
            _global.givemoney(- _global[type + "money"]);
         }
      }
   }
};
_global.gunswitch = function()
{
   if(_global.reloading == true)
   {
      _global["reloadprog" + _global.gunout] = _global.reloadprog;
   }
   if(_global.gun == _global.gun1)
   {
      _global.gun = _global.gun2;
      _global.gunout = 2;
      c = new Color(_root.gun1);
      c.setTint(255,255,255,100);
      _root.gun1._alpha = 40;
      c = new Color(_root.gun2);
      c.setTint(255,255,255,0);
      _root.gun2._alpha = 100;
   }
   else
   {
      _global.gun = _global.gun1;
      _global.gunout = 1;
      c = new Color(_root.gun2);
      c.setTint(255,255,255,100);
      _root.gun2._alpha = 40;
      c = new Color(_root.gun1);
      c.setTint(255,255,255,0);
      _root.gun1._alpha = 100;
   }
   _global.reloading = false;
   _global.giveammo(_global["ammo" + _global.gunout]);
   if(_global["ammo" + _global.gunout] < 1)
   {
      _global.reload();
   }
   if(_global["reloadprog" + _global.gunout] > 0)
   {
      _global.reload();
   }
   if(_global.gun == "chainsaw")
   {
      _root.redicle.gotoAndStop(2);
   }
   else
   {
      _root.redicle.gotoAndStop(1);
   }
};
_global.dayover = function()
{
   _global.autofiring = false;
   _global.reloading = false;
   _global.mininum = 0;
   _root.wall2.gotoAndStop(_global.walllvl);
   j = 0;
   while(j < _global.enemynum)
   {
      type = _global["enemy" + j];
      i = -5;
      while(i < _global[type + "num"] + 5)
      {
         removeMovieClip(_root[type + i]);
         unloadMovie(_root[type + i]);
         _root[type + i].removeMovieClip();
         _root[type + i].unloadMovie();
         i++;
      }
      j++;
   }
   _root.swordshit.unloadMovie();
   _root.pausescreen.removeMovieClip();
   _global.planereset("plane0");
   _global.ammo1 = _global[_global.gun1 + "maxammo"];
   _global.ammo2 = _global[_global.gun2 + "maxammo"];
   _global.ammo = _global.ammo1;
   _global.gunout = 1;
   _global.gun = _global.gun1;
   _global.giveammo(_global[_global.gun1 + "maxammo"]);
   _global.daygo = false;
   i = 0;
   while(i < _global.twrslots)
   {
      _root["drawtwrslot" + i].clear();
      i++;
   }
   _root.fisty._x = 999999;
   _root.fisty.removeMovieClip();
   _root.fisty.unloadMovie();
   _root.spartatext.removeMovieClip();
   _root.flagred.removeMovieClip();
   _root.flagblue.removeMovieClip();
   _root.bomber.removeMovieClip();
   _root.gotoAndStop("buy");
   _root.mainmenu._y = 9999;
};
_global.quit = function()
{
   _global.autofiring = false;
   _global.reloading = false;
   _global.mininum = 0;
   _root.wall2.gotoAndStop(_global.walllvl);
   j = 0;
   while(j < _global.enemynum)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         removeMovieClip(_root[type + i]);
         i++;
      }
      j++;
   }
   _root.fisty._x = 999999;
   _root.fisty.removeMovieClip();
   _root.fisty.unloadMovie();
   _global.planereset("plane0");
   _global.ammo1 = _global[_global.gun1 + "maxammo"];
   _global.ammo2 = _global[_global.gun2 + "maxammo"];
   _global.ammo = _global.ammo1;
   _global.gunout = 1;
   _global.gun = _global.gun1;
   _global.giveammo(_global[_global.gun1 + "maxammo"]);
   _global.daygo = false;
   i = 0;
   while(i < _global.twrslots)
   {
      _root["drawtwrslot" + i].clear();
      i++;
   }
   _root.spartatext.removeMovieClip();
   _root.flagred.removeMovieClip();
   _root.flagblue.removeMovieClip();
   _root.bomber.removeMovieClip();
   _root.mainmenu._y = 9999;
};
_global.fire = function()
{
   if(_global[_global.gun + "bullets"] == true)
   {
      ran = Math.random() * 100;
      kickmod = _root.redicle.sized * 0.3;
      acc = 3 - _global[_global.gun + "acc"];
      hitX = _root._xmouse + Math.sin(ran) * acc * kickmod * Math.random();
      hitY = _root._ymouse + Math.cos(ran) * acc * kickmod * Math.random();
      _root.redicle.sized += acc * 60;
      _global.hittest(hitX,hitY);
   }
   else
   {
      if(_global.gun == "shotgun" or _global.gun == "dao12")
      {
         hitX = _root._xmouse;
         hitY = _root._ymouse;
         _global.hittest(hitX,hitY);
         acc = 3 - _global[_global.gun + "acc"];
         p = 0;
         while(p < _global[_global.gun + "shots"])
         {
            ran = Math.random() * 100;
            hitX = _root._xmouse + Math.sin(ran) * _global[_global.gun + "spread"] * Math.random();
            hitY = _root._ymouse + Math.cos(ran) * _global[_global.gun + "spread"] * Math.random();
            _global.hittest(hitX,hitY);
            p++;
         }
         _root.redicle.sized += acc * 60;
      }
      if(_global.gun == "flamer")
      {
         ran = Math.random() * 100;
         kickmod = _root.redicle.sized * 0.3;
         acc = 3 - _global[_global.gun + "acc"];
         hitX = _root._xmouse + Math.sin(ran) * acc * kickmod * Math.random();
         hitY = _root._ymouse + Math.cos(ran) * acc * kickmod * Math.random();
         _root.redicle.sized += _global[_global.gun + "acc"] * 60;
         _global.flamerhittest(hitX,hitY);
      }
   }
   _root[_global.gun].start();
   if(_global.gametype != 5)
   {
      _global.giveammo(_global["ammo" + _global.gunout] - 1);
   }
   else
   {
      _global.musicshots = _global.musicshots + 1;
   }
   if(_global["ammo" + _global.gunout] < 1)
   {
      _global.reload();
      if(_global.gun == "chainsaw")
      {
         _root.chainsawGo.stop();
         _root.chainsawFinish.start();
      }
   }
   _global.shotsfired = _global.shotsfired + 1;
};
_global.hittest = function(hitX, hitY)
{
   hit = 0;
   j = 0;
   while(j < _global.enemynum)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         if(j == 0 or j == 1)
         {
            if(_root[type + i].action == "fallback" or _root[type + i].action == "fall")
            {
               if(_root[type + i].hitTest(hitX,hitY,false))
               {
                  _global.enemyhit(i,_global[_global.gun + "dmg"],type,false);
                  hit = 1;
                  _global.shotshit = _global.shotshit + 1;
                  _global.puffblooder(hitX,hitY);
                  if(_global.gun != "chainsaw")
                  {
                     break;
                  }
               }
            }
            else if(Math.abs(hitX - _root[type + i]._x) < _root[type + "hitx"] and Math.abs(hitY - _root[type + i]._y) < _root[type + "hity"])
            {
               if(_root[type + i].action != "dead")
               {
                  _global.enemyhit(i,_global[_global.gun + "dmg"],type,false);
                  hit = 1;
                  _global.shotshit = _global.shotshit + 1;
                  if(j == 0 or j == 1 or j == 3 or j == 4)
                  {
                     _global.puffblooder(hitX,hitY);
                  }
                  if(_global.gun != "chainsaw")
                  {
                     break;
                  }
               }
            }
         }
         else if(Math.abs(hitX - _root[type + i]._x) < _root[type + "hitx"] and Math.abs(hitY - _root[type + i]._y) < _root[type + "hity"])
         {
            if(_root[type + i].action != "dead")
            {
               _global.enemyhit(i,_global[_global.gun + "dmg"],type,false);
               hit = 1;
               _global.shotshit = _global.shotshit + 1;
               if(j == 0 or j == 1 or j == 3 or j == 4)
               {
                  _global.puffblooder(hitX,hitY);
               }
               if(_global.gun != "chainsaw")
               {
                  break;
               }
            }
         }
         i++;
      }
      j++;
   }
   if(hit == 0)
   {
      if(hitY > 140)
      {
         _global.puffduster(hitX,hitY);
      }
   }
};
_global.findshield = function()
{
   _global.shieldmod = 1;
   i = 0;
   while(i < _global.twrslots)
   {
      if(_root["twrslot" + i]._currentframe == 8)
      {
         _global.shieldmod -= _global.shieldmod * (_root["twrslot" + i].tower.amt / 100);
      }
      i++;
   }
   if(_global.shieldmod > 0.99)
   {
      _global.shieldmod = 0.99;
   }
   _root.infobox.shield = 100 - Math.round(_global.shieldmod * 100) + "%";
};
_global.flamerhittest = function(hitX, hitY)
{
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         if(Math.abs(hitX - _root[type + i]._x) < _root[type + "hitx"] + _global.flamerspread and Math.abs(hitY - _root[type + i]._y) < _root[type + "hitx"] + _global.flamerspread)
         {
            if(_root[type + i].action != "dead")
            {
               ran = random(2);
               if(ran == 0)
               {
                  _root[type + i].onfire = true;
                  _root[type + i].flamedmg = _global.flamerdmg;
                  _root[type + i].flame.gotoAndStop(2);
                  _root[type + i].flame._alpha = 100;
               }
               _global.shotshit = _global.shotshit + 1;
            }
         }
         i++;
      }
      j++;
   }
   _root.flamesound.start();
   _root.attachMovie("flame","flame" + _global.pnum,_global.pnum + 10000);
   _root["flame" + _global.pnum]._x = hitX;
   _root["flame" + _global.pnum]._y = hitY;
   _global.pnum = _global.pnum + 1;
};
_global.quake = function()
{
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      if(type == "sword" or type == "gunner" or type == "term")
      {
         i = 0;
         while(i < _global[type + "num"])
         {
            if(type == "term")
            {
               if(_root[type + i].action == "walk")
               {
                  _root[type + i].man.gotoAndPlay("fall");
               }
            }
            else if(_root[type + i].action == "walk" or _root[type + i].action == "attack")
            {
               ran = random(2);
               if(ran == 0 or _root[type + i].action == "attack" or _root[type + i]._x > _root.wall._x - 80)
               {
                  _root[type + i].man.gotoAndPlay("fallback");
                  _root[type + i].action = "fallback";
               }
               else
               {
                  _root[type + i].man.gotoAndPlay("fall");
                  _root[type + i].action = "fall";
               }
            }
            i++;
         }
      }
      j++;
   }
   _global.shake = 10;
   _global.shakin = true;
};
_global.quakerfire = function()
{
   _global.quake();
   j = 0;
   while(j < _global.enemynum + 1)
   {
      type = _global["enemy" + j];
      if(type != "sword" and type != "gunner" and type != "jet" and type != "apache" and type != "plane")
      {
         i = 0;
         while(i < _global[type + "num"])
         {
            if(_root[type + i].action != "dead" and _root[type + i]._x > 0)
            {
               _global.enemyhit(i,_global.quakerdmg,type);
            }
            i++;
         }
      }
      if(type == "sword" or type == "gunner")
      {
         i = 0;
         while(i < _global[type + "num"])
         {
            if(_root[type + i].action != "dead" and _root[type + i]._x > 0)
            {
               _global.enemyhit(i,Math.random() * _global.quakerdmg * 0.2,type);
            }
            i++;
         }
      }
      j++;
   }
   _global.giveammo(_global["ammo" + _global.gunout] - 1);
   if(_global["ammo" + _global.gunout] < 1)
   {
      _global.reload();
   }
   _root.quaker.start();
   _global.shotsfired = _global.shotsfired + 1;
};
_global.fanhittest = function(X, Y, amt, rad)
{
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      if(type == "sword" or type == "gunner")
      {
         i = 0;
         while(i < _global[type + "num"])
         {
            dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.3,2) + Math.pow(Y - _root[type + i]._y,2));
            if(dist < rad and _root[type + i].action == "walk")
            {
               slow = 1 - amt;
               _root[type + i].speed *= slow;
               if(_root[type + i].speed < _root[type + i].minspeed)
               {
                  _root[type + i].speed = _root[type + i].minspeed;
               }
            }
            i++;
         }
      }
      j++;
   }
};
_global.teslahittest = function(X, Y, twr)
{
   highX = -500;
   highI = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         Xp = _root[type + i]._x + (_root.wall._y - _root[type + i]._y) * 0.5;
         if(_root[type + i].action != "dead" and Xp > highX)
         {
            dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.5,2) + Math.pow(Y - _root[type + i]._y,2));
            if(dist < _root[twr].tower.rad)
            {
               highI = i;
               highX = Xp;
               hightype = type;
            }
         }
         i++;
      }
      j++;
   }
   if(highX > 0)
   {
      _root[twr].tower.Target = _root[hightype + highI]._name;
      _root[twr].tower.Targeti = highI;
      _root[twr].tower.Targettype = hightype;
      _root[twr].tower.light._alpha = 90;
      _global.enemyhit(highI,_root[twr].tower.dmg,hightype);
      _root.zap.start();
   }
};
_global.flamefagtest = function(X, Y, dmg, rad)
{
   highI = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      rand = random(2);
      if(rand == 0)
      {
         i = 0;
         while(i < _global[type + "num"])
         {
            if(_root[type + i].action != "dead" and _root[type + i].onfire != true)
            {
               dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.3,2) + Math.pow(Y - _root[type + i]._y,2));
               if(dist < rad)
               {
                  highI = i;
                  found = 1;
                  hightype = type;
               }
            }
            i++;
         }
      }
      else
      {
         i = _global[type + "num"];
         while(i > -1)
         {
            if(_root[type + i].action != "dead" and _root[type + i].onfire != true)
            {
               dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.3,2) + Math.pow(Y - _root[type + i]._y,2));
               if(dist < rad)
               {
                  highI = i;
                  found = 1;
                  hightype = type;
               }
            }
            i--;
         }
      }
      j++;
   }
   if(found == 1)
   {
      found = 0;
      _root.flamesound.start();
      _root[hightype + highI].onfire = true;
      _root[hightype + highI].flamedmg = dmg;
      _root[hightype + highI].flame.gotoAndStop(2);
      _root[hightype + highI].flame._alpha = 100;
   }
};
_global.laserfire = function(i, dmg, type)
{
   _global.shake = 3;
   _global.shakin = true;
   _root.attachMovie("laserpew","laserpew" + _global.pnum,_global.pnum + 9374);
   _root["laserpew" + _global.pnum]._x = _root[type + i]._x;
   _root["laserpew" + _global.pnum]._y = _root[type + i]._y;
   _global.pnum = _global.pnum + 1;
   _root.lasersound.start();
   _global.enemyhit(i,dmg,type);
};
_global.laserfindtarget = function(named)
{
   foundtype = 0;
   foundtype = 0;
   h = _global.enemynum - 3;
   while(h > -1)
   {
      htype = _global["enemy" + h];
      if(_global[htype + "num"] > 0)
      {
         j = 0;
         while(j < _global[htype + "num"])
         {
            if(_root[htype + j]._x > 0 and _root[htype + j].action != "dead")
            {
               inum = j;
               foundtype = 1;
            }
            if(foundtype == 1)
            {
               type = htype;
            }
            j++;
         }
      }
      if(foundtype == 1)
      {
         type = htype;
         break;
      }
      h--;
   }
   highX = 0;
   highI = 0;
   itype = type;
   _root[named].tower.gotTarget = false;
   i = 0;
   while(i < _global[itype + "num"])
   {
      X = _root[itype + i]._x - (_root[itype + i]._y - _root.wall._y) / 2;
      if(X > highX and _root[itype + i].action != "dead")
      {
         highI = i;
         highX = X;
         type = itype;
         _root[named].tower.gotTarget = true;
         _root[named].tower.Target = _root[type + i]._name;
         _root[named].tower.Targeti = i;
         _root[named].tower.Targettype = type;
      }
      i++;
   }
};
_global.fistpunch = function(X, Y)
{
   hit = 0;
   rad = _global.fistyrad;
   dmg = _global.fistydmg;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.5,2) + Math.pow(Y - _root[type + i]._y,2));
         if(dist < rad and _root[type + i].action != "dead")
         {
            damage = rad / dist * dmg;
            _global.enemyboomhit(i,damage,type,X,Y);
         }
         i++;
      }
      j++;
   }
   _global.shakin = 1;
   _global.shake = 15;
   _root.fist.start();
};
_global.missilefindtarget = function(named)
{
   j = 0;
   while(j < _global.enemynum - 3)
   {
      jtype = _global["enemy" + j];
      if(_global[jtype + "num"] > 0)
      {
         type = jtype;
      }
      j++;
   }
   foundtype = 0;
   h = _global.enemynum - 3;
   while(h > -1)
   {
      htype = _global["enemy" + h];
      if(_global[htype + "num"] > 0)
      {
         j = 0;
         while(j < _global[htype + "num"])
         {
            if(_root[htype + j]._x > 0 and _root[htype + j].action != "dead")
            {
               inum = j;
               foundtype = 1;
            }
            if(foundtype == 1)
            {
               type = htype;
            }
            j++;
         }
      }
      if(foundtype == 1)
      {
         type = htype;
         break;
      }
      h--;
   }
   ran = inum;
   _root[named].Target = _root[type + ran]._name;
   i = 0;
   while(_root[type + ran]._x < 0 or _root[type + ran]._x > _root.wall._x - 100)
   {
      ran = random(_global[type + "num"]);
      _root[named].Target = _root[type + ran]._name;
      i++;
      if(i > 15)
      {
         break;
      }
   }
};
_global.missileboomtest = function(type, X, Y, dmg, rad)
{
   i = 0;
   while(i < _global[type + "num"])
   {
      dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.5,2) + Math.pow(Y - _root[type + i]._y,2));
      if(dist < rad and _root[type + i].action != "dead")
      {
         damage = rad / dist * dmg;
         _global.enemyboomhit(i,damage,type,X,Y);
      }
      i++;
   }
};
_global.missileboom = function(X, Y, dmg, rad)
{
   _root.attachMovie("missileboom","missileboom" + _global.pnum,_global.pnum + 10000);
   _root["missileboom" + _global.pnum]._x = X;
   _root["missileboom" + _global.pnum]._y = Y;
   _global.pnum = _global.pnum + 1;
   hit = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.5,2) + Math.pow(Y - _root[type + i]._y,2));
         if(dist < rad and _root[type + i].action != "dead")
         {
            damage = rad / dist * dmg;
            _global.enemyboomhit(i,damage,type,X,Y);
         }
         i++;
      }
      j++;
   }
   _root.explosion.start();
};
_global.amissileboom = function(X, Y)
{
   _root.attachMovie("missileboom","missileboom" + _global.pnum,_global.pnum + 10000);
   _root["missileboom" + _global.pnum]._x = X;
   _root["missileboom" + _global.pnum]._y = Y;
   _root.explosion.start();
   _global.pnum = _global.pnum + 1;
   _global.dmghouse(_global.apachedmg);
};
_global.jmissileboom = function(X, Y)
{
   _root.attachMovie("missileboom","missileboom" + _global.pnum,_global.pnum + 10000);
   _root["missileboom" + _global.pnum]._x = X;
   _root["missileboom" + _global.pnum]._y = Y;
   _root.explosion.start();
   _global.pnum = _global.pnum + 1;
   _global.dmghouse(_global.jetdmg);
};
_global.mmissileboom = function(X, Y)
{
   _root.attachMovie("missileboom","missileboom" + _global.pnum,_global.pnum + 10000);
   _root["missileboom" + _global.pnum]._x = X;
   _root["missileboom" + _global.pnum]._y = Y;
   _root.explosion.start();
   _global.pnum = _global.pnum + 1;
   _global.dmghouse(_global.mechmissiledmg);
};
_global.fatassmissileboom = function(X, Y)
{
   _root.mushroom.gotoAndPlay(2);
   _root.mushroomsound.start();
   _global.pnum = _global.pnum + 1;
   _global.dmghouse(_global.planedmg);
   _global.shakin = 1;
   _global.shake = 10;
};
_global.truckboom = function(X, Y, dmg, rad)
{
   hit = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      type = _global["enemy" + j];
      i = 0;
      while(i < _global[type + "num"])
      {
         dist = Math.sqrt(Math.pow((X - _root[type + i]._x) * 0.5,2) + Math.pow(Y - _root[type + i]._y,2));
         if(dist < rad and _root[type + i].action != "dead")
         {
            damage = rad / dist * dmg;
            _global.enemyboomhit(i,damage,type,X,Y);
         }
         i++;
      }
      j++;
   }
   _root.mushroomsound.start();
};
_global.addgunman = function()
{
   _global.gunmen = _global.gunmen + 1;
   _root.infobox.gunmen = _global.gunmen;
   _global.gunmancost += _global.gunmancostinc;
};
_global.addrepairman = function()
{
   _global.repairmen = _global.repairmen + 1;
   _root.infobox.repairmen = _global.repairmen;
   _global.repairmancost += _global.repairmancostinc;
};
_global.buttoncheck = function()
{
   i = 1;
   while(i < 13)
   {
      if(_global.gunset == true)
      {
         if(_global["have" + _root.buyscreen["button" + i].weapon] == true)
         {
            _root.buyscreen["button" + i]._alpha = 100;
         }
         else
         {
            _root.buyscreen["button" + i]._alpha = 40;
         }
      }
      else if(_global.money >= _global["twr" + _root.buyscreen["button" + i].tower + "cost"] and _root.buyscreen["button" + i].tower != "blank")
      {
         _root.buyscreen["button" + i]._alpha = 100;
      }
      else
      {
         _root.buyscreen["button" + i]._alpha = 40;
      }
      i++;
   }
};
_global.spawnbomber = function()
{
   _root.attachMovie("bomber","bomber",_global.guydepthnum);
   _root.bomber._x = -200;
   _root.bomber._y = 100;
   _root.bomber.rot = 0.2;
   _global.guydepthnum = _global.guydepthnum + 1;
};
_global.swordreset = function(named)
{
   _root[named]._rotation = 0;
   if(_global.moonraker == true)
   {
      _root[named]._xscale = -100;
   }
   else
   {
      _root[named]._xscale = 100;
   }
   _root[named]._yscale = 100;
   _root[named]._x = random(600) - 650;
   _root[named]._y = Math.random() * 116 + 240;
   if(_root._currentframe != 3)
   {
      _root[named].swapDepths(Math.round(_root[named]._y * 10));
   }
   _root[named].man.gotoAndPlay(random(18) + 1);
   _root[named].maxspeed = Math.random() * 0.5 + 1.3;
   if(_global.gametype == 5)
   {
      _root[named]._x = -50;
      _root[named].maxspeed = 2;
      _root[named]._y = 375 - _root.M[_root[named].note + "code"] * 7.5;
   }
   _root[named].Tx = 450 + (_root[named]._y - 240) * 0.5 - wallbuff;
   if(_global.gametype == 3)
   {
      if(_global.spartannum > 299)
      {
         _root[named].removeMovieClip();
      }
      else
      {
         _global.spartannum = _global.spartannum + 1;
      }
      _root[named].minspeed = 0.8;
      _root[named].health = _global.spartanmaxhealth;
   }
   else
   {
      _root[named].minspeed = 0.4;
      _root[named].health = _global.swordmaxhealth;
   }
   if(_global.gametype == 4)
   {
      _root[named].maxspeed = Math.random() * 0.4 + 0.6;
      c = new Color(_root[named].man);
      c.setTint(0,100,0,random(30) + 10);
   }
   _root[named].speed = _root[named].maxspeed;
   _root[named].action = "walk";
   _root[named].sat = false;
};
_global.gunnerreset = function(named)
{
   _root[named]._rotation = 0;
   _root[named]._xscale = 100;
   _root[named]._yscale = 100;
   _root[named]._x = random(600) - 650;
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y;
   _root[named].swapDepths(Math.round(_root[named]._y * 10));
   if(_global.gametype == 2)
   {
      _root[named].wallbuff = 10;
   }
   else
   {
      _root[named].wallbuff = random(50) + 40;
   }
   _root[named].Tx = _root.wall._x + (_root[named]._y - _root.wall._y) * 0.5 - _root[named].wallbuff;
   _root[named].man.gotoAndPlay(random(12) + 1);
   _root[named].maxspeed = Math.random() * 0.5 + 1.6;
   _root[named].minspeed = 0.4;
   _root[named].speed = _root[named].maxspeed;
   _root[named].action = "walk";
   _root[named].health = _global.gunnermaxhealth;
   _root[named].sat = false;
};
_global.jeepreset = function(named)
{
   _root[named]._rotation = 0;
   _root[named]._xscale = 100;
   _root[named]._yscale = 100;
   _root[named]._x = random(1200) - 1700;
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y;
   _root[named].swapDepths(Math.round(_root[named]._y * 10));
   _root[named].wallbuff = random(100) + 270;
   _root[named].Tx = _root.wall._x + (_root[named]._y - _root.wall._y) * 0.5 - _root[named].wallbuff;
   _root[named].man.gotoAndStop(1);
   _root[named].maxspeed = Math.random() * 2 + 4.6;
   _root[named].minspeed = 1;
   _root[named].speed = _root[named].maxspeed * 1.5;
   _root[named].action = "walk";
   _root[named].health = _global.jeepmaxhealth;
   _root[named].sat = false;
   _root[named].sounded = false;
   if(_global.gametype == 7)
   {
      _root[named].Tx = 800;
      _root[named]._y = Math.random() * 120 + 240;
      _root[named]._x = random(700) - 750;
      _root[named].dir = random(2);
      if(_root[named].dir == 1)
      {
         _root[named].speed = - _root[named].speed;
         _root[named].Tx = -100;
         _root[named]._x = random(700) + 1400;
         _root[named]._xscale = -100;
      }
      if(_root[named].badguy == true)
      {
         c = new Color(_root[named]);
         c.setTint(200,0,0,25);
      }
   }
};
_global.termreset = function(named)
{
   _root[named]._rotation = 0;
   _root[named]._xscale = 100;
   _root[named]._yscale = 100;
   _root[named]._x = random(300) - 350;
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y;
   _root[named].swapDepths(Math.round(_root[named]._y * 10));
   if(_global.gametype == 2)
   {
      _root[named].wallbuff = 10;
   }
   else
   {
      _root[named].wallbuff = 50;
   }
   _root[named].Tx = _root.wall._x + (_root[named]._y - _root.wall._y) * 0.5 - _root[named].wallbuff;
   _root[named].man.gotoAndPlay(random(40) + 1);
   _root[named].maxspeed = Math.random() * 0.1 + 0.9;
   _root[named].minspeed = 0.5;
   _root[named].speed = _root[named].maxspeed;
   _root[named].action = "walk";
   _root[named].health = _global.termmaxhealth;
   _root[named].sat = false;
};
_global.tankreset = function(named)
{
   _root[named]._rotation = 0;
   _root[named]._xscale = 100;
   _root[named]._yscale = 100;
   _root[named]._x = random(400) - 600;
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y;
   _root[named].swapDepths(Math.round((_root[named]._y + 3) * 10));
   _root[named].wallbuff = random(100) + 350;
   _root[named].Tx = _root.wall._x + (_root[named]._y - _root.wall._y) * 0.5 - _root[named].wallbuff;
   _root[named].man.gotoAndPlay(1);
   _root[named].maxspeed = 2;
   _root[named].minspeed = 0.5;
   _root[named].speed = _root[named].maxspeed;
   _root[named].action = "walk";
   _root[named].health = _global.tankmaxhealth;
   _root[named].sat = false;
};
_global.truckreset = function(named)
{
   _root[named]._x = -500;
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y;
   _root[named].swapDepths(Math.round((_root[named]._y + 13) * 10));
   _root[named].wallbuff = 70;
   _root[named].wait = 0;
   _root[named].going = false;
   _root[named].Tx = _root.wall._x + (_root[named]._y - _root.wall._y) * 0.5 - _root[named].wallbuff;
   _root[named].man.gotoAndStop(1);
   _root[named].maxspeed = 12;
   _root[named].minspeed = 0.5;
   _root[named].speed = _root[named].maxspeed;
   _root[named].health = _global.truckmaxhealth;
   _root[named].action = "walk";
   _root[named].sat = false;
};
_global.jetreset = function(named)
{
   _root[named]._x = random(2000) - 2300;
   _root[named]._y = Math.random() * 100 + 150;
   _root[named].swapDepths(Math.round((_root[named]._y + 120) * 10));
   _root[named].Tx = Math.random() * 120 + 140;
   _root[named].man.gotoAndPlay(random(45));
   _root[named].maxspeed = 3;
   _root[named].minspeed = 0.5;
   _root[named]._rotation = 0;
   _root[named].yspeed = 0;
   _root[named].xspeed = 0;
   _root[named].amax = 40;
   _root[named].speed = _root[named].maxspeed;
   _root[named].hspeed = Math.random() * 0.05 + 0.05;
   _root[named].hnum = Math.random() * 3.141592653589793 * 2;
   _root[named].hamt = Math.random() * 0.3 + 0.05;
   _root[named].action = "walk";
   _root[named].man.shadow._alpha = 10;
   _root[named].health = _global.jetmaxhealth;
   _root[named].sat = false;
};
_global.apachereset = function(named)
{
   _root[named]._x = random(900) - 1200;
   _root[named]._y = Math.random() * 60 + 90;
   _root[named].swapDepths(Math.round((_root[named]._y + 3) * 10));
   _root[named].Tx = Math.random() * 140 + 40;
   _root[named].man.gotoAndPlay(1);
   _root[named].maxspeed = 5;
   _root[named].minspeed = 0.5;
   _root[named].amax = 80;
   _root[named].speed = _root[named].maxspeed;
   _root[named].hspeed = Math.random() * 0.01 + 0.01;
   _root[named].hnum = Math.random() * 3.141592653589793 * 2;
   _root[named].hamt = Math.random() * 0.2 + 0.01;
   _root[named].action = "walk";
   _root[named].health = _global.apachemaxhealth;
   _root[named].sat = false;
};
_global.mechreset = function(named)
{
   _root[named]._rotation = 0;
   _root[named]._xscale = 100;
   _root[named]._yscale = 100;
   _root[named]._x = -100 - random(300);
   _root[named]._y = Math.random() * _root.wall.wallheight + _root.wall._y - 30;
   _root[named].swapDepths(Math.round((_root[named]._y + 50) * 10));
   _root[named].man.gotoAndPlay(random(80) + 2);
   _root[named].fadenum = 0;
   _root[named].fadespeed = 2;
   _root[named]._alpha = 100;
   _root[named].fadewait = 100;
   _root[named].action = "walk";
   _root[named].health = _global.mechmaxhealth;
   _root[named].sat = false;
};
_global.highX = 0;
_global.CF = function()
{
   highX = 0;
   highI = 0;
   j = 0;
   while(j < _global.enemynum - 3)
   {
      itype = _global["enemy" + j];
      i = 0;
      while(i < _global[itype + "num"])
      {
         X = _root[itype + i]._x + (_root.wall._y - _root[itype + i]._y) * 0.5;
         if(X > _global.highX and _root[itype + i].action != "dead" and _global.health > 0)
         {
            highI = i;
            _global.highX = X;
            _root.flagred._x = _root[itype + i]._x + 2;
            _root.flagred._y = _root[itype + i]._y + 12;
            if(_root[itype + i].action == "attack")
            {
               _global.youwin();
               _global.score = _global.zminutes * 60 + _global.zseconds;
               _global.scoretype = "seconds";
            }
         }
         i++;
      }
      j++;
   }
};
var mouseListener = new Object();
mouseListener.onMouseWheel = function(delta)
{
   if(_global.gun2 != "blank" and _global.daygo == true)
   {
      _global.gunswitch();
   }
};
Mouse.addListener(mouseListener);
wallbuff = 20;
_root.wall.stop();
_global.setguys();
_global.swordnum = 10;
_global.guydepthnum = 0;
_root.bkg.sun._alpha = 0;
var birds = new Sound(this);
birds.attachSound("birds");
_global.sword2reset = function(named)
{
   _root.swordshit[named]._rotation = 0;
   if(_global.moonraker == true)
   {
      _root.swordshit[named]._xscale = -100;
   }
   else
   {
      _root.swordshit[named]._xscale = 100;
   }
   _root.swordshit[named]._yscale = 100;
   _root.swordshit[named]._x = random(600) - 650;
   _root.swordshit[named]._y = Math.random() * 116 + 240;
   _root.swordshit[named].man.gotoAndPlay(random(18) + 1);
   _root.swordshit[named].maxspeed = Math.random() * 0.5 + 1.3;
   _root.swordshit[named].Tx = 450 + (_root.swordshit[named]._y - 240) * 0.5 - 15;
   _root.swordshit[named].minspeed = 0.4;
   _root.swordshit[named].health = _global.swordmaxhealth;
   _root.swordshit[named].speed = _root.swordshit[named].maxspeed;
   _root.swordshit[named].action = "walk";
   _root.swordshit[named].sat = false;
};
_root.startguys = function()
{
   birds.start();
   birds.onSoundComplete = function()
   {
      birds.start();
   };
   swordhitx = 10;
   swordhity = 18;
   type = "sword";
   _root.createEmptyMovieClip("swordshit",-16270);
   i = 0;
   while(i < _global[type + "num"])
   {
      _root.swordshit.attachMovie(type,type + i,_root.swordshit.getNextHighestDepth());
      _global.sword2reset(type + i);
      i++;
   }
   ga = 0;
};
_root.startguys();
this.onEnterFrame = function()
{
   i = 0;
   while(i < _global.swordnum)
   {
      s = "sword" + i;
      if(_root.swordshit[s].action == "walk")
      {
         if(_root.swordshit[s]._x > _root.swordshit[s].Tx)
         {
            _root.swordshit[s].action = "attack";
            _root.swordshit[s].man.gotoAndPlay("attack");
         }
         _root.swordshit[s]._x += _root.swordshit[s].speed;
      }
      if(_root.swordshit[s].health < 0)
      {
         _root.swordshit[s].onfire = false;
      }
      i++;
   }
   _global.health = _global.maxhealth;
   ga++;
   if(ga > 50)
   {
      highX = -30;
      highI = 0;
      j = 0;
      while(j < _global.enemynum - 3)
      {
         itype = _global["enemy" + j];
         i = 0;
         while(i < _global[itype + "num"])
         {
            X = _root.swordshit[itype + i]._x + (_root.wall2._y - _root.swordshit[itype + i]._y) * 0.5;
            if(X > highX and _root.swordshit[itype + i].action != "dead")
            {
               highI = i;
               highX = X;
               type = itype;
            }
            i++;
         }
         j++;
      }
      if(_root.swordshit[type + highI]._x > 5 and _root.swordshit[type + highI].health > 0)
      {
         _root.gunsound.start();
         _root.house["flash" + random(3)].gotoAndPlay("shoot");
         i = highI;
         _root.swordshit[type + i].health -= _global.gunmandmg;
         if(_root.swordshit[type + i].health <= 0)
         {
            if(_root.swordshit[type + i].action == "walk")
            {
               _root.swordshit[type + i].man.gotoAndPlay("deadrun");
            }
            else
            {
               _root.swordshit[type + i].man.gotoAndPlay("dead");
            }
            _root.swordshit[type + i].action = "dead";
         }
      }
      ga = 0;
   }
};
Mouse.show();
stop();
