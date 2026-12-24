onClipEvent(keyDown){
   if(Key.isDown(13))
   {
      cheated = false;
      novelty = false;
      if(this.text.toLowerCase() == "die another day")
      {
         if(_global.godmode == false)
         {
            _global.godmode = true;
            this.text = "god mode";
         }
         else
         {
            _global.godmode = false;
            this.text = "god mode OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "goldfinger")
      {
         if(_global.godfisty == false)
         {
            _global.godfisty = true;
            _global.givehelp();
            _root.helpbox.text.gotoAndStop("fisty");
            this.text = "unlocked fisty mcbeefpunch";
         }
         else
         {
            _global.godfisty = false;
            this.text = "fisty mcbeefpunch OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "from russia with love")
      {
         if(_global.godammo == false)
         {
            _global.godammo = true;
            this.text = "unlimited ammo";
         }
         else
         {
            _global.godammo = false;
            this.text = "unlimited ammo OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "diamonds are forever")
      {
         if(_global.godmoney == false)
         {
            _global.godmoney = true;
            this.text = "unlimited money";
         }
         else
         {
            _global.godmoney = false;
            this.text = "unlimited money OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "the world is not enough")
      {
         _global.giveallguns();
         this.text = "all weapons";
         cheated = true;
      }
      if(this.text.toLowerCase() == "live and let die")
      {
         if(_global.godwall == false)
         {
            _global.godwall = true;
            _global.walllvl = 6;
            _root.wall2.gotoAndStop(_global.walllvl);
            this.text = "full wall";
         }
         else
         {
            _global.godwall = false;
            _global.walllvl = 1;
            _root.wall2.gotoAndStop(_global.walllvl);
            this.text = "full wall OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "the living daylights")
      {
         if(_global.livingdaylights == false)
         {
            _global.livingdaylights = true;
            this.text = "shorter day length";
         }
         else
         {
            _global.livingdaylights = false;
            this.text = "shorter day length OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "octopussy")
      {
         if(_global.octopussy == false)
         {
            _global.godoctopussy = true;
            _global.makeoctopussy();
            this.text = "more tower slots";
         }
         else
         {
            _global.godoctopussy = false;
            _global.makeoctopussy();
            this.text = "more tower slots OFF";
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "moonraker")
      {
         if(_global.moonraker == false)
         {
            _global.moonraker = true;
            this.text = "enemies moonwalk";
            type = "sword";
            i = 0;
            while(i < _global.swordnum)
            {
               s = "sword" + i;
               _root.swordshit[s]._xscale = -100;
               i++;
            }
         }
         else
         {
            _global.moonraker = false;
            this.text = "enemies moonwalk OFF";
            type = "sword";
            i = 0;
            while(i < _global.swordnum)
            {
               s = "sword" + i;
               _root.swordshit[s]._xscale = 100;
               i++;
            }
         }
         cheated = true;
      }
      if(this.text.toLowerCase() == "storm the house" or this.text.toLowerCase() == "stormthehouse")
      {
         this.text = "lol.  try again.";
         novelty = true;
      }
      if(this.text.toLowerCase() == "storm the house sucks" or this.text.toLowerCase() == "this game sucks" or this.text.toLowerCase() == "this sucks" or this.text.toLowerCase() == "sth sucks")
      {
         this.text = "well you know what?  YOU SUCK";
         novelty = true;
      }
      if(this.text.toLowerCase() == "fuck" or this.text.toLowerCase() == "shit" or this.text.toLowerCase() == "pussy" or this.text.toLowerCase() == "cunt" or this.text.toLowerCase() == "bitch" or this.text.toLowerCase() == "ass" or this.text.toLowerCase() == "asshole" or this.text.toLowerCase() == "fag" or this.text.toLowerCase() == "faggot" or this.text.toLowerCase() == "bastard" or this.text.toLowerCase() == "teabag" or this.text.toLowerCase() == "arabian sungoggles on a windy day")
      {
         this.text = "you e-mail your mother with that keyboard?";
         novelty = true;
      }
      if(cheated == false)
      {
         if(novelty == false)
         {
            this.text = "";
         }
         _root.beep.start();
      }
      else
      {
         _root.reloadFINISH.start();
         _global.cheated = true;
      }
   }
}
