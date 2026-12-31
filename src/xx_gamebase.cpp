#include "xx_zstd.h"
#include "xx_opus.h"
#include "xx_embeds.h"
#include "xx_gamebase.h"
#include "xx_capture.h"
#include "xx_console.h"
#include "xx_bmtext.h"
#include <typeinfo>

#ifdef _WIN32
#include <mmsystem.h>   // timeBeginPeriod / timeEndPeriod
#endif

namespace xx {

    struct GameBase::FPSOverlay {
        BMText text;
        Shader_QuadData background;
        double sampleStart{};
        int32_t frames{}, value{ -1 };
        bool hdr{}, vsync{};
        float frameLimit{ -1.f };

        void SetValue(int32_t value_) {
            auto info = DXGetOutputInfo();
            if (value_ >= 0 && value == value_ && hdr == info.hdrActive && vsync == info.vsync
                && frameLimit == info.maxFrameRate) return;
            value = value_;
            hdr = info.hdrActive;
            vsync = info.vsync;
            frameLimit = info.maxFrameRate;
            auto limit = frameLimit > 0.f ? std::format("{}", int(std::lround(frameLimit))) : "OFF";
            text.SetText(std::format("FPS: {}  HDR: {}  VSYNC: {}  LIMIT: {}",
                value < 0 ? "--" : std::to_string(value), hdr ? "ON" : "OFF", vsync ? "ON" : "OFF", limit));
            text.SyncDraw();
            background.Fill({ 0, 0, 1, 1 }, { 8, 8 }, text.size + XY{ 16, 8 }, 0, { 0, 0, 0, 192 });
        }
    };

#ifdef _WIN32
    namespace {
        std::string Win32ErrorText(unsigned long error) {
            if (!error) return "unknown Win32 error";
            wchar_t buffer[512]{};
            auto count = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                nullptr, error, 0, buffer, static_cast<DWORD>(std::size(buffer)), nullptr);
            if (!count) return std::format("Win32 error {}", error);
            while (count && (buffer[count - 1] == L'\r' || buffer[count - 1] == L'\n' || buffer[count - 1] == L' ')) --count;
            int bytes = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(count), nullptr, 0, nullptr, nullptr);
            if (bytes <= 0) return std::format("Win32 error {}", error);
            std::string result(static_cast<size_t>(bytes), '\0');
            WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(count), result.data(), bytes, nullptr, nullptr);
            return result;
        }
    }
#endif
	
    /**************************************************************************************************/
    // xx_game.h
    /**************************************************************************************************/

#ifdef __APPLE__
    void MacSelectASCIIInputSource();
#endif

    // Call from Init or Run.
    void GameBase::DisableIME() {
        imeDisabled = true;
#ifdef WIN32
        ImmDisableIME(0);
#elif defined(__APPLE__)
        MacSelectASCIIInputSource();
#endif
    }

    void GameBase::ExecuteDelayUpdates() {
    	auto e = delayUpdates.len;
        for (int32_t i = 0; i < e; ++i) {
            delayUpdates[i]();
        }
    	assert(e == delayUpdates.len);		// avoid unsafe design
    	delayUpdates.Clear();
    }

    // Recalculate layout after a window resize.
    void GameBase::ResizeCalc() {
        worldMinXY = { 0, 0 };
        worldMaxXY = windowSize;
        if (windowSize.x / designSize.x > windowSize.y / designSize.y) {
            scale = windowSize.y / designSize.y;
            size.y = designSize.y;
            size.x = windowSize.x / scale;
        }
        else {
            scale = windowSize.x / designSize.x;
            size.x = designSize.x;
            size.y = windowSize.y / scale;
        }
        size_2 = size * 0.5f;
    };

    // for framebuffer only
    void GameBase::SetWindowSize(XY siz) {
        if (siz.x < 1.f) siz.x = 1.f;
        if (siz.y < 1.f) siz.y = 1.f;
        windowSize = siz;
        ResizeCalc();
    }

    void GameBase::Viewport() {
        DXViewport((int)windowSize.x, (int)windowSize.y);
    }

    void GameBase::Clear(RGBA8 c) {
        DXClear(c);
    }

	void GameBase::SetDefaultClearColor(RGBA8 c) {
		clearColor = c;
	}

    void GameBase::BlendFunc(BlendState const& state) {
        if (blend != state) {
            ShaderEnd();
            blend = state;
            DXSetBlend(state);
        }
    }

    void GameBase::BlendFunc() {
        blend = blendDefault;
        DXSetBlend(blendDefault);
    }


    void GameBase::SetBlendPremultipliedAlpha(bool e_) {
        if (e_) {
            BlendFunc({ BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add });
        }
        else {
            BlendFunc({ BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha, BlendOp::Add });
        }
    }

    void GameBase::SetDefaultBlendPremultipliedAlpha(bool e_) {
        if (e_) {
            blendDefault = { BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add };
        }
        else {
            blendDefault = { BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha, BlendOp::Add };
        }
    }

    void GameBase::ShaderEnd() {
        if (shader) {
            shader->End();
            shader = {};
        }
    }
    
    std::string GameBase::ToSearchPath(std::string_view dir) {
        std::string s;

        dir = Trim(dir);
        if (dir.empty()) {
            printf("dir is empty");
            throw dir;
        }

        // Replace backslashes with forward slashes and remove .\ and ./ sequences.
        for (size_t i = 0, siz = dir.size(); i < siz; i++) {
            if (dir[i] == '.' && (dir[i + 1] == '\\' || dir[i + 1] == '/')) {
                ++i;
                continue;
            }
            else if (dir[i] == '\\') {
                s.push_back('/');
            }
            else {
                s.push_back(dir[i]);
            }
        }
        if (s.empty()) {
            printf("dir is empty");
            throw dir;
        }

        // Ensure the path ends with '/'.
        if (s.back() != '/') {
            s.push_back('/');
        }

        return s;
    }

    void GameBase::SearchPathAdd(std::string_view dir, bool insertToFront) {
        auto s = ToSearchPath(dir);
        if (!IsAbsolutePathName(s)) {
            s.insert(0, rootPath);
        }

        if (insertToFront) {
            searchPaths.insert(searchPaths.begin(), std::move(s));
        }
        else {
            searchPaths.push_back(std::move(s));
        }
    }

    // Search for fn in searchPaths; return an empty string if no match is found.
    std::string GameBase::GetFullPath(std::string_view fn, bool fnIsFileName) {
        // prepare
        fn = Trim(fn);

        // is absolute path?
        if (IsAbsolutePathName(fn))
            return std::string(fn);

		// no search path?
		if (searchPaths.empty()) {
			auto cp = std::filesystem::current_path();
			tmpPath = cp / (std::u8string_view&)fn;
			if (std::filesystem::exists(tmpPath)) {
				if (fnIsFileName && std::filesystem::is_regular_file(tmpPath)
					|| std::filesystem::is_directory(tmpPath)) {
					return U8AsString(tmpPath.u8string());
				}
			}
			// not found
			return {};
		}

        // Search each configured path.
        for (size_t i = 0, e = searchPaths.size(); i < e; ++i) {
            tmpPath = (std::u8string&)searchPaths[i];
            tmpPath /= (std::u8string_view&)fn;
			if (std::filesystem::exists(tmpPath)) {
				if (fnIsFileName && std::filesystem::is_regular_file(tmpPath)
					|| std::filesystem::is_directory(tmpPath)) {
					return U8AsString(tmpPath.u8string());
				}
			}
        }
        // not found
        return {};
    }


	Data GameBase::LoadFileDataWithFullPath(std::string_view fp) {
		auto d = ReadAllBytes_sv(fp);
		if (!d) return d;
		TryZstdDecompress(d);
		return d;
	}

	// Resolve the file path and read all file data.
	Data GameBase::LoadFileData(std::string_view fn) {
		auto p = GetFullPath(fn);
		if (p.empty()) throw fn;
		return LoadFileDataWithFullPath(p);
	}

	// copy or decompress
	Data GameBase::LoadDataFromData(uint8_t const* buf, size_t len) {
		if (IsZstdCompressedData(buf, len)) {
			Data d;
			ZstdDecompress({ (char*)buf, len }, d);
			return d;
		}
		return { buf, len };
	}

	Data GameBase::LoadDataFromData(Span d) {
		return LoadDataFromData((uint8_t*)d.buf, d.len);
	}

    Shared<Texture> GameBase::LoadTextureFromData(void* buf_, size_t len_, bool pngAutoPremultiplyAlpla_) {
		if (IsZstdCompressedData(buf_, len_)) {	// zstd
			Data d;
			ZstdDecompress({ (char*)buf_, len_ }, d);
			return MakeShared<Texture>(xx::LoadTexture(d));
		}
        return MakeShared<Texture>(xx::LoadTexture(buf_, len_, pngAutoPremultiplyAlpla_));
    }

	Shared<Texture> GameBase::LoadTextureFromData(Span d, bool pngAutoPremultiplyAlpla_) {
		return LoadTextureFromData(d.buf, d.len, pngAutoPremultiplyAlpla_);
	}

    Shared<Texture> GameBase::LoadTexture(std::string_view fn, bool pngAutoPremultiplyAlpla_) {
		auto fp = GetFullPath(fn);
		auto d = ReadAllBytes_sv(fp);
		return LoadTextureFromData(d, pngAutoPremultiplyAlpla_);
    }

	Frame GameBase::TryLoadFrame(std::string_view fn, bool pngAutoPremultiplyAlpha_) {
		auto fp = GetFullPath(fn);
		if (fp.empty()) {
			CoutN("Failed to find texture: ", fn);
			return {};
		}
		auto d = LoadFileDataWithFullPath(fp);
		if (!d) {
			CoutN("Failed to read texture: ", fp);
			return {};
		}
		auto tex = LoadTextureFromData(d, pngAutoPremultiplyAlpha_);
		if (!tex || !*tex) {
			CoutN("Failed to load texture: ", fp);
			return {};
		}
		return Frame(std::move(tex));
	}




	static constexpr std::u32string_view cDefaultSysFontChars = UR"(啊阿埃挨哎唉哀皑癌蔼矮艾碍爱隘鞍氨安俺按暗岸胺案肮昂盎凹敖熬翱袄傲奥懊澳芭捌扒叭吧笆八疤巴拔跋靶把耙坝霸罢爸白柏百摆佰败拜稗斑班搬扳般颁板版扮拌伴瓣半办绊邦帮梆榜膀绑棒磅蚌镑傍谤苞胞包褒剥薄雹保堡饱宝抱报暴豹鲍爆杯碑悲卑北辈背贝钡倍狈备惫焙被奔苯本笨崩绷甭泵蹦迸逼鼻比鄙笔彼碧蓖蔽毕毙毖币庇痹闭敝弊必辟壁臂避陛鞭边编贬扁便变卞辨辩辫遍标彪膘表鳖憋别瘪彬斌濒滨宾摈兵冰柄丙秉饼炳病并玻菠播拨钵波博勃搏铂箔伯帛舶脖膊渤泊驳捕卜哺补埠不布步簿部怖擦猜裁材才财睬踩采彩菜蔡餐参蚕残惭惨灿苍舱仓沧藏操糙槽曹草厕策侧册测层蹭插叉茬茶查碴搽察岔差诧拆柴豺搀掺蝉馋谗缠铲产阐颤昌猖场尝常长偿肠厂敞畅唱倡超抄钞朝嘲潮巢吵炒车扯撤掣彻澈郴臣辰尘晨忱沉陈趁衬撑称城橙成呈乘程惩澄诚承逞骋秤吃痴持匙池迟弛驰耻齿侈尺赤翅斥炽充冲虫崇宠抽酬畴踌稠愁筹仇绸瞅丑臭初出橱厨躇锄雏滁除楚础储矗搐触处揣川穿椽传船喘串疮窗幢床闯创吹炊捶锤垂春椿醇唇淳纯蠢戳绰疵茨磁雌辞慈瓷词此刺赐次聪葱囱匆从丛凑粗醋簇促蹿篡窜摧崔催脆瘁粹淬翠村存寸磋撮搓措挫错搭达答瘩打大呆歹傣戴带殆代贷袋待逮怠耽担丹单郸掸胆旦氮但惮淡诞弹蛋当挡党荡档刀捣蹈倒岛祷导到稻悼道盗德得的蹬灯登等瞪凳邓堤低滴迪敌笛狄涤翟嫡抵底地蒂第帝弟递缔颠掂滇碘点典靛垫电佃甸店惦奠淀殿碉叼雕凋刁掉吊钓调跌爹碟蝶迭谍叠丁盯叮钉顶鼎锭定订丢东冬董懂动栋侗恫冻洞兜抖斗陡豆逗痘都督毒犊独读堵睹赌杜镀肚度渡妒端短锻段断缎堆兑队对墩吨蹲敦顿囤钝盾遁掇哆多夺垛躲朵跺舵剁惰堕蛾峨鹅俄额讹娥恶厄扼遏鄂饿恩而儿耳尔饵洱二贰发罚筏伐乏阀法珐藩帆番翻樊矾钒繁凡烦反返范贩犯饭泛坊芳方肪房防妨仿访纺放菲非啡飞肥匪诽吠肺废沸费芬酚吩氛分纷坟焚汾粉奋份忿愤粪丰封枫蜂峰锋风疯烽逢冯缝讽奉凤佛否夫敷肤孵扶拂辐幅氟符伏俘服浮涪福袱弗甫抚辅俯釜斧脯腑府腐赴副覆赋复傅付阜父腹负富讣附妇缚咐噶嘎该改概钙盖溉干甘杆柑竿肝赶感秆敢赣冈刚钢缸肛纲岗港杠篙皋高膏羔糕搞镐稿告哥歌搁戈鸽胳疙割革葛格蛤阁隔铬个各给根跟耕更庚羹埂耿梗工攻功恭龚供躬公宫弓巩汞拱贡共钩勾沟苟狗垢构购够辜菇咕箍估沽孤姑鼓古蛊骨谷股故顾固雇刮瓜剐寡挂褂乖拐怪棺关官冠观管馆罐惯灌贯光广逛瑰规圭硅归龟闺轨鬼诡癸桂柜跪贵刽辊滚棍锅郭国果裹过哈骸孩海氦亥害骇酣憨邯韩含涵寒函喊罕翰撼捍旱憾悍焊汗汉夯杭航壕嚎豪毫郝好耗号浩呵喝荷菏核禾和何合盒貉阂河涸赫褐鹤贺嘿黑痕很狠恨哼亨横衡恒轰哄烘虹鸿洪宏弘红喉侯猴吼厚候后呼乎忽瑚壶葫胡蝴狐糊湖弧虎唬护互沪户花哗华猾滑画划化话槐徊怀淮坏欢环桓还缓换患唤痪豢焕涣宦幻荒慌黄磺蝗簧皇凰惶煌晃幌恍谎灰挥辉徽恢蛔回毁悔慧卉惠晦贿秽会烩汇讳诲绘荤昏婚魂浑混豁活伙火获或惑霍货祸击圾基机畸稽积箕肌饥迹激讥鸡姬绩缉吉极棘辑籍集及急疾汲即嫉级挤几脊己蓟技冀季伎祭剂悸济寄寂计记既忌际妓继纪嘉枷夹佳家加荚颊贾甲钾假稼价架驾嫁歼监坚尖笺间煎兼肩艰奸缄茧检柬碱碱拣捡简俭剪减荐槛鉴践贱见键箭件健舰剑饯渐溅涧建僵姜将浆江疆蒋桨奖讲匠酱降蕉椒礁焦胶交郊浇骄娇嚼搅铰矫侥脚狡角饺缴绞剿教酵轿较叫窖揭接皆秸街阶截劫节桔杰捷睫竭洁结解姐戒藉芥界借介疥诫届巾筋斤金今津襟紧锦仅谨进靳晋禁近烬浸尽劲荆兢茎睛晶鲸京惊精粳经井警景颈静境敬镜径痉靖竟竞净炯窘揪究纠玖韭久灸九酒厩救旧臼舅咎就疚鞠拘狙疽居驹菊局咀矩举沮聚拒据巨具距踞锯俱句惧炬剧捐鹃娟倦眷卷绢撅攫抉掘倔爵觉决诀绝均菌钧军君峻俊竣浚郡骏喀咖卡咯开揩楷凯慨刊堪勘坎砍看康慷糠扛抗亢炕考拷烤靠坷苛柯棵磕颗科壳咳可渴克刻客课肯啃垦恳坑吭空恐孔控抠口扣寇枯哭窟苦酷库裤夸垮挎跨胯块筷侩快宽款匡筐狂框矿眶旷况亏盔岿窥葵奎魁傀馈愧溃坤昆捆困括扩廓阔垃拉喇蜡腊辣啦莱来赖蓝婪栏拦篮阑兰澜谰揽览懒缆烂滥琅榔狼廊郎朗浪捞劳牢老佬姥酪烙涝勒乐雷镭蕾磊累儡垒擂肋类泪棱楞冷厘梨犁黎篱狸离漓理李里鲤礼莉荔吏栗丽厉励砾历利僳例俐痢立粒沥隶力璃哩俩联莲连镰廉怜涟帘敛脸链恋炼练粮凉梁粱良两辆量晾亮谅撩聊僚疗燎寥辽潦了撂镣廖料列裂烈劣猎琳林磷霖临邻鳞淋凛赁吝拎玲菱零龄铃伶羚凌灵陵岭领另令溜琉榴硫馏留刘瘤流柳六龙聋咙笼窿隆垄拢陇楼娄搂篓漏陋芦卢颅庐炉掳卤虏鲁麓碌露路赂鹿潞禄录陆戮驴吕铝侣旅履屡缕虑氯律率滤绿峦挛孪滦卵乱掠略抡轮伦仑沦纶论萝螺罗逻锣箩骡裸落洛骆络妈麻玛码蚂马骂嘛吗埋买麦卖迈脉瞒馒蛮满蔓曼慢漫谩芒茫盲氓忙莽猫茅锚毛矛铆卯茂冒帽貌贸么玫枚梅酶霉煤没眉媒镁每美昧寐妹媚门闷们萌蒙檬盟锰猛梦孟眯醚靡糜迷谜弥米秘觅泌蜜密幂棉眠绵冕免勉娩缅面苗描瞄藐秒渺庙妙蔑灭民抿皿敏悯闽明螟鸣铭名命谬摸摹蘑模膜磨摩魔抹末莫墨默沫漠寞陌谋牟某拇牡亩姆母墓暮幕募慕木目睦牧穆拿哪呐钠那娜纳氖乃奶耐奈南男难囊挠脑恼闹淖呢馁内嫩能妮霓倪泥尼拟你匿腻逆溺蔫拈年碾撵捻念娘酿鸟尿捏聂孽啮镊镍涅您柠狞凝宁拧泞牛扭钮纽脓浓农弄奴努怒女暖虐疟挪懦糯诺哦欧鸥殴藕呕偶沤啪趴爬帕怕琶拍排牌徘湃派攀潘盘磐盼畔判叛乓庞旁耪胖抛咆刨炮袍跑泡呸胚培裴赔陪配佩沛喷盆砰抨烹澎彭蓬棚硼篷膨朋鹏捧碰坯砒霹批披劈琵毗啤脾疲皮匹痞僻屁譬篇偏片骗飘漂瓢票撇瞥拼频贫品聘乒坪苹萍平凭瓶评屏坡泼颇婆破魄迫粕剖扑铺仆莆葡菩蒲埔朴圃普浦谱曝瀑期欺栖戚妻七凄漆柒沏其棋奇歧畦崎脐齐旗祈祁骑起岂乞企启契砌器气迄弃汽泣讫掐洽牵扦钎铅千迁签仟谦乾黔钱钳前潜遣浅谴堑嵌欠歉枪呛腔羌墙蔷强抢橇锹敲悄桥瞧乔侨巧鞘撬翘峭俏窍切茄且怯窃钦侵亲秦琴勤芹擒禽寝沁青轻氢倾卿清擎晴氰情顷请庆琼穷秋丘邱球求囚酋泅趋区蛆曲躯屈驱渠取娶龋趣去圈颧权醛泉全痊拳犬券劝缺炔瘸却鹊榷确雀裙群然燃冉染瓤壤攘嚷让饶扰绕惹热壬仁人忍韧任认刃妊纫扔仍日戎茸蓉荣融熔溶容绒冗揉柔肉茹蠕儒孺如辱乳汝入褥软阮蕊瑞锐闰润若弱撒洒萨腮鳃塞赛三叁伞散桑嗓丧搔骚扫嫂瑟色涩森僧莎砂杀刹沙纱傻啥煞筛晒珊苫杉山删煽衫闪陕擅赡膳善汕扇缮墒伤商赏晌上尚裳梢捎稍烧芍勺韶少哨邵绍奢赊蛇舌舍赦摄射慑涉社设砷申呻伸身深娠绅神沈审婶甚肾慎渗声生甥牲升绳省盛剩胜圣师失狮施湿诗尸虱十石拾时什食蚀实识史矢使屎驶始式示士世柿事拭誓逝势是嗜噬适仕侍释饰氏市恃室视试收手首守寿授售受瘦兽蔬枢梳殊抒输叔舒淑疏书赎孰熟薯暑曙署蜀黍鼠属术述树束戍竖墅庶数漱恕刷耍摔衰甩帅栓拴霜双爽谁水睡税吮瞬顺舜说硕朔烁斯撕嘶思私司丝死肆寺嗣四伺似饲巳松耸怂颂送宋讼诵搜艘擞嗽苏酥俗素速粟僳塑溯宿诉肃酸蒜算虽隋随绥髓碎岁穗遂隧祟孙损笋蓑梭唆缩琐索锁所塌他它她塔獭挞蹋踏胎苔抬台泰酞太态汰坍摊贪瘫滩坛檀痰潭谭谈坦毯袒碳探叹炭汤塘搪堂棠膛唐糖倘躺淌趟烫掏涛滔绦萄桃逃淘陶讨套特藤腾疼誊梯剔踢锑提题蹄啼体替嚏惕涕剃屉天添填田甜恬舔腆挑条迢眺跳贴铁帖厅听烃汀廷停亭庭艇通桐酮瞳同铜彤童桶捅筒统痛偷投头透凸秃突图徒途涂屠土吐兔湍团推颓腿蜕褪退吞屯臀拖托脱鸵陀驮驼椭妥拓唾挖哇蛙洼娃瓦袜歪外豌弯湾玩顽丸烷完碗挽晚皖惋宛婉万腕汪王亡枉网往旺望忘妄威巍微危韦违桅围唯惟为潍维苇萎委伟伪尾纬未蔚味畏胃喂魏位渭谓尉慰卫瘟温蚊文闻纹吻稳紊问嗡翁瓮挝蜗涡窝我斡卧握沃巫呜钨乌污诬屋无芜梧吾吴毋武五捂午舞伍侮坞戊雾晤物勿务悟误昔熙析西硒矽晰嘻吸锡牺稀息希悉膝夕惜熄烯溪汐犀檄袭席习媳喜铣洗系隙戏细瞎虾匣霞辖暇峡侠狭下厦夏吓掀锨先仙鲜纤咸贤衔舷闲涎弦嫌显险现献县腺馅羡宪陷限线相厢镶香箱襄湘乡翔祥详想响享项巷橡像向象萧硝霄削哮嚣销消宵淆晓小孝校肖啸笑效楔些歇蝎鞋协挟携邪斜胁谐写械卸蟹懈泄泻谢屑薪芯锌欣辛新忻心信衅星腥猩惺兴刑型形邢行醒幸杏性姓兄凶胸匈汹雄熊休修羞朽嗅锈秀袖绣墟戌需虚嘘须徐许蓄酗叙旭序畜恤絮婿绪续轩喧宣悬旋玄选癣眩绚靴薛学穴雪血勋熏循旬询寻驯巡殉汛训讯逊迅压押鸦鸭呀丫芽牙蚜崖衙涯雅哑亚讶焉咽阉烟淹盐严研蜒岩延言颜阎炎沿奄掩眼衍演艳堰燕厌砚雁唁彦焰宴谚验殃央鸯秧杨扬佯疡羊洋阳氧仰痒养样漾邀腰妖瑶摇尧遥窑谣姚咬舀药要耀椰噎耶爷野冶也页掖业叶曳腋夜液一壹医揖铱依伊衣颐夷遗移仪胰疑沂宜姨彝椅蚁倚已乙矣以艺抑易邑屹亿役臆逸肄疫亦裔意毅忆义益溢诣议谊译异翼翌绎茵荫因殷音阴姻吟银淫寅饮尹引隐印英樱婴鹰应缨莹萤营荧蝇迎赢盈影颖硬映哟拥佣臃痈庸雍踊蛹咏泳涌永恿勇用幽优悠忧尤由邮铀犹油游酉有友右佑釉诱又幼迂淤于盂榆虞愚舆余俞逾鱼愉渝渔隅予娱雨与屿禹宇语羽玉域芋郁吁遇喻峪御愈欲狱育誉浴寓裕预豫驭鸳渊冤元垣袁原援辕园员圆猿源缘远苑愿怨院曰约越跃钥岳粤月悦阅耘云郧匀陨允运蕴酝晕韵孕匝砸杂栽哉灾宰载再在咱攒暂赞赃脏葬遭糟凿藻枣早澡蚤躁噪造皂灶燥责择则泽贼怎增憎曾赠扎喳渣札轧铡闸眨栅榨咋乍炸诈摘斋宅窄债寨瞻毡詹粘沾盏斩辗崭展蘸栈占战站湛绽樟章彰漳张掌涨杖丈帐账仗胀瘴障招昭找沼赵照罩兆肇召遮折哲蛰辙者锗蔗这浙珍斟真甄砧臻贞针侦枕疹诊震振镇阵蒸挣睁征狰争怔整拯正政帧症郑证芝枝支吱蜘知肢脂汁之织职直植殖执值侄址指止趾只旨纸志挚掷至致置帜峙制智秩稚质炙痔滞治窒中盅忠钟衷终种肿重仲众舟周州洲诌粥轴肘帚咒皱宙昼骤珠株蛛朱猪诸诛逐竹烛煮拄瞩嘱主著柱助蛀贮铸筑住注祝驻抓爪拽专砖转撰赚篆桩庄装妆撞壮状椎锥追赘坠缀谆准捉拙卓桌琢茁酌啄着灼浊兹咨资姿滋淄孜紫仔籽滓子自渍字鬃棕踪宗综总纵邹走奏揍租足卒族祖诅阻组钻纂嘴醉最罪尊遵昨左佐柞做作坐座鹌鹑麋醍醐鹈鹕鱿鲅鲈屄屌肏驸髯饴钛轶蹉跎蹊跷邋遢谀谛豇诏蟋蟀蟑螂蜥蜴蝈蜱蝼薇蕨苜蓿腴腱腚腩羿纨绔绫糍粑筱祯禅榻睾皈皓皙瓴琦玑玺牝犰狳煲熵槿梵栾桀骜枸杞枳觊觎旮旯撸薅摒戾惆怅怵怼憔悴悖悚惴忐忑忒廿黏嶙峋崆峒岐孑孓蚍蜉孢孬孱嬛嬢娑貂夭囫囵嗔呓咄咩沓睚眦哔哒哞哧唧叽叵叱咤卍卐卦唠叨匕兀耋耄饕餮冥兮眸冇囧胄魑魅魍魉俑袈裟骷髅祂。、《！》，“？” `~1!2@3#4$5%6^7&8*9(0)-_=+[{]}\|;:'",<.>/?aAbBcCdDeEfFgGhHiIjJkKlLmMnNoOpPqQrRsStTuUvVwWxXyYzZ·←↑→↓（）：曜榄橄珀琥瑙绯翡钴「」×▼)"sv;

	GameBase::GameBase() {
		instance = this;
		console.Emplace();
	}

	GameBase::~GameBase() {
		fpsOverlay.reset();
		console.Reset();       // release console nodes before the engine members go away
        ShutdownCapture();
        DXShutdown();
        GamepadTerminate();
		if (wnd) {
            delete wnd;
			wnd = {};
		}
#ifdef WIN32
        if (eventForDelay) {
            CloseHandle((HANDLE)eventForDelay);
            eventForDelay = {};
        }
        timeEndPeriod(1);
#endif
	}

	void GameBase::SetMousePointerVisible(bool visible_) {
        if (wnd) wnd->SetCursorVisible(visible_);
	}

    void GameBase::SetMinimumWindowSize(XY size_) {
        if (size_.x == 0 || size_.y == 0) size_ = minSize;
        minSize = size_;
        if (!wnd) return;
        wnd->SetMinimumClientSize((int)size_.x, (int)size_.y);
        auto client = wnd->ClientSize();
        if (wnd->Mode() == SystemWindowMode::Windowed
            && (client.width < size_.x || client.height < size_.y)) {
            wnd->SetMode(SystemWindowMode::Windowed,
                std::max(client.width, (int)size_.x), std::max(client.height, (int)size_.y));
        }
    }

	void GameBase::SetFullScreenMode(XY size_) {
        if (!wnd) return;
        auto size = size_.x > 0 && size_.y > 0
            ? size_ : XY{ (float)SystemWindow::PrimaryMonitorSize().width, (float)SystemWindow::PrimaryMonitorSize().height };
        if (wnd->SetMode(SystemWindowMode::Fullscreen, (int)size.x, (int)size.y)) {
            isFullScreen = true;
            isBorderless = false;
            pendingModeChange = true;
        }
	}

	void GameBase::SetWindowMode(XY size_) {
        if (!wnd) return;
        // A zero size asks SystemWindow to restore the last windowed client size.
        if (wnd->SetMode(SystemWindowMode::Windowed, (int)size_.x, (int)size_.y)) {
            isFullScreen = false;
            isBorderless = false;
            pendingModeChange = true;
        }
	}

	void GameBase::SetBorderlessMode(bool b) {
        if (!wnd) return;
        if (b) {
            if (wnd->SetMode(SystemWindowMode::Borderless)) {
                isFullScreen = true;
                isBorderless = true;
                pendingModeChange = true;
            }
        }
        else {
            SetWindowMode();
        }
	}

	// example: SleepSecs(cDelta - (PlatformTime() - time));
	void GameBase::SleepSecs(double secs) {
#ifdef WIN32
		if (secs > 0) {
			WaitForSingleObjectEx((HANDLE)eventForDelay, DWORD(secs * 1000.0 + 0.5), FALSE);
		}
#else
		for (; secs > 0.003; secs -= 0.003) Sleep(3);
#endif
	}




	Shared<SoundSource> GameBase::LoadSoundSourceFromData(uint8_t* buf, size_t len, bool looping) {
		assert(!IsZstdCompressedData(buf, len));
		auto rtv = MakeShared<SoundSource>();
		if (len >= 12 && std::memcmp(buf, "RIFF", 4) == 0 && std::memcmp(buf + 8, "WAVE", 4) == 0) {
			auto ok = rtv->LoadWavMemory(buf, len);
			assert(ok);
		} else {
			auto numChannels = LoadOpusMemory(tmpFloats, buf, len);
			assert(numChannels > 0);
			auto r = rtv->LoadRawWaveInterleaved(tmpFloats.buf, tmpFloats.len, numChannels);
			assert(!r);
		}
		if (looping) {
			rtv->SetLooping(true);
		}
		return rtv;
	}

	Shared<SoundSource> GameBase::LoadSoundSourceFromData(Span data_, bool looping) {
		return LoadSoundSourceFromData(data_.buf, data_.len, looping);
	}

	Shared<SoundSource> GameBase::LoadSoundSource(std::string_view fn, bool looping) {
		auto d = LoadFileData(fn);
		assert(d);
		return LoadSoundSourceFromData(d.buf, d.len, looping);
	}

	Shared<SoundSource> GameBase::TryLoadSoundSource(std::string_view fn, bool looping) {
		auto p = GetFullPath(fn);
		if (p.empty()) {
			CoutN("Failed to find sound: ", fn);
			return {};
		}
		auto d = LoadFileDataWithFullPath(p);
		if (!d) {
			CoutN("Failed to read sound: ", p);
			return {};
		}
		auto rtv = MakeShared<SoundSource>();
		if (d.len >= 12 && std::memcmp(d.buf, "RIFF", 4) == 0 && std::memcmp(d.buf + 8, "WAVE", 4) == 0) {
			if (!rtv->LoadWavMemory(d.buf, d.len)) {
				CoutN("Failed to decode wav: ", p);
				return {};
			}
		} else {
			auto numChannels = LoadOpusMemory(tmpFloats, d.buf, d.len);
			if (numChannels <= 0) {
				CoutN("Failed to decode opus: ", p);
				return {};
			}
			if (rtv->LoadRawWaveInterleaved(tmpFloats.buf, tmpFloats.len, numChannels)) {
				CoutN("Failed to load opus wave: ", p);
				return {};
			}
		}
		if (looping) {
			rtv->SetLooping(true);
		}
		return rtv;
	}

	unsigned int GameBase::GetActiveVoiceCount() {
		return sound.GetActiveVoiceCount();
	}

	SoundHandle GameBase::PlayAudio(Shared<SoundSource> const& ss_, float volume_, float pan_, float speed_) {
		if (mute || audioVolume < 0.01f) return 0;
		return sound.Play(ss_, volume_ * audioVolume, pan_, speed_);
	}

	SoundHandle GameBase::PlayMusic(Shared<SoundSource> const& ss_, float volume_, float pan_, float speed_, bool loop_) {
		if (mute) volume_ = 0.f;
		return sound.PlayBGM(ss_, volume_ * musicVolume, pan_, speed_, loop_);
	}


	void GameBase::SetMasterVolume(float v_) {
		masterVolume = v_;
		sound.SetGlobalVolume(v_);
	}
	void GameBase::SetAudioVolume(float v_) {
		audioVolume = v_;
	}
	void GameBase::SetMusicVolume(float v_) {
		musicVolume = v_;
		sound.SetBGMVolume(v_);
	}
	void GameBase::SetMute(bool m_) {
		mute = m_;
		if (m_) {
			sound.StopAll(false);
			sound.SetBGMVolume(0.f);
		}
		else {
			sound.SetBGMVolume(musicVolume);
		}
	}



	namespace {
		// An active modal has already been checked all the way to the UI root.
		template<typename T>
		T* FindUIInputRoot(T* node, Node const* modal = nullptr) {
			while (node) {
				if (node == modal) return node;
				if (!node->IsShown() || !node->enabled) return nullptr;
				auto parent = node->parent.TryGetPointer();
				if (!parent) return !modal && !node->parent.h && node->isUIRoot ? node : nullptr;
				auto index = node->indexAtParentChildren;
				if (index < 0 || index >= parent->children.len || parent->children[index].pointer != node) return nullptr;
				node = parent;
			}
			return nullptr;
		}

		Node const* ActiveUIModal(GameBase const& game) {
			for (auto i = game.uiModalStack.len - 1; i >= 0; --i) {
				auto node = game.uiModalStack[i].TryGetPointer();
				if (FindUIInputRoot(node)) return node;
			}
			return {};
		}

		bool IsMouseInUIGrid(GameBase const& game) {
			auto p = game.mousePos;
			auto size = game.uiGrid.worldSize;
			return p.x >= 0 && p.x < size.x && p.y >= 0 && p.y < size.y;
		}
	}

	bool GameBase::IsUIInputAllowed(Node const* node_) const {
		return FindUIInputRoot(node_, ActiveUIModal(*this)) != nullptr;
	}

	bool GameBase::GameInputBlocked() const {
		return (console && console->visible) || ActiveUIModal(*this);
	}

	Node* GameBase::GetUIInputRoot(Node* owner) const {
		return FindUIInputRoot(owner, ActiveUIModal(*this));
	}

	GameBase::UIHoverCacheSuspension::UIHoverCacheSuspension(GameBase& game_)
		: game(game_), enabled(game_.uiHoverCacheEnabled) {
		game.uiHoverCacheEnabled = false;
		game.uiHoverCacheValid = false;
	}

	GameBase::UIHoverCacheSuspension::~UIHoverCacheSuspension() {
		game.uiHoverCacheValid = false;
		game.uiHoverCacheEnabled = enabled;
	}

	bool GameBase::IsUIHoverAllowed(Node const* node_) const {
		return QueryUIHover(node_, false);
	}

	bool GameBase::IsUIScrollViewHoverAllowed(Node const* node_) {
		// Authorize only the initial hover query in the audited Update body.
		// Queries from user code always remain live and cannot populate the cache.
		auto reuse = uiHoverCacheEnabled;
		uiHoverCacheEnabled = false;
		return QueryUIHover(node_, reuse);
	}

	bool GameBase::QueryUIHover(Node const* node_, bool reuse) const {
		if (!IsUIInputAllowed(node_) || !node_->PosInArea(mousePos)) return false;
		if (!IsMouseInUIGrid(*this)) return false;
		auto cell = (mousePos * uiGrid._1_cellSize).As<int32_t>();
		if (reuse && uiHoverCacheValid && uiHoverCachePosition == mousePos
			&& (!uiHoverCacheTop.h || uiHoverCacheTop)) {
			auto top = uiHoverCacheTop.TryGetPointer();
			return !top || node_->Owns(top);
		}
		Node const* top{};
		// Read the cell directly so hover checks cannot replace an active event query.
		for (auto index : uiGrid.cells[cell.y * uiGrid.gridSize.x + cell.x]) {
			auto candidate = static_cast<Node const*>(uiGrid.NodeAt(index).ud);
			if (!candidate || !IsUIInputAllowed(candidate) || !candidate->PosInArea(mousePos)) continue;
			if (!top || candidate->z > top->z) top = candidate;
		}
		if (reuse) {
			uiHoverCacheTop = top ? WeakFromThis(const_cast<Node*>(top)) : Weak<Node>{};
			uiHoverCachePosition = mousePos;
			uiHoverCacheValid = true;
		}
		return !top || node_->Owns(top);
	}

	void GameBase::CancelUIMouseHandler() {
		if (auto handler = uiHandler.Lock()) {
			if (handler->IsBaseOf<MouseEventHandlerNode>()) static_cast<MouseEventHandlerNode*>(handler.pointer)->pressedInScissor = false;
			handler->hovered = false;
			if (handler->IsBaseOf<InteractionNode>()) static_cast<InteractionNode*>(handler.pointer)->LostFocus();
			if (uiHandler.TryGetPointer() == handler.pointer) uiHandler.Reset();
		}
	}

	void GameBase::PushUIModal(Weak<Node> node_) {
		auto node = node_.Lock();
		if (!node) return;
		RemoveUIModal(node.pointer);
		uiModalStack.Emplace(std::move(node_));
		if (ActiveUIModal(*this)) CancelGameMouse();
		if (uiHandler && !IsUIInputAllowed(uiHandler.TryGetPointer())) CancelUIMouseHandler();
		GetUIKeyboardHandler();
	}

	void GameBase::RemoveUIModal(Node const* node_) {
		for (auto i = uiModalStack.len - 1; i >= 0; --i) {
			if (!uiModalStack[i] || uiModalStack[i].TryGetPointer() == node_) uiModalStack.RemoveAt(i);
		}
	}

	void GameBase::CollectUIMouseTargets() {
		// Mouse capture can deliver positions outside the grid during a drag.
		if (!IsMouseInUIGrid(*this)) {
			uiGrid.results.Clear();
			return;
		}
		uiGrid.ForeachPoint(mousePos);

		// search results -> tmpZNodes
		for (auto& i : uiGrid.results) {
			auto o = (Node*)uiGrid.NodeAt(i).ud;
			assert(o->typeId >= 10);
			tmpZNodes.Emplace(o->z, o);
		}

		// Sort by z in descending order.
		std::sort(tmpZNodes.buf, tmpZNodes.buf + tmpZNodes.len
			, ZNode::GreaterThanComparer);

		// Convert to weak references.
		for (auto& zn : tmpZNodes) {
			tmpWNodes.Emplace(WeakFromThis((MouseEventHandlerNode*)zn.n));
		}
		tmpZNodes.Clear();
	}

	void GameBase::HandleMouseMove(XY mp_) {
		mousePos = mp_;
		mouseInWindow = !mp_.IsOutOfEdge(windowSize);
		UpdateUILayout();

		// A single move can cross both the button edge and the drag threshold.
		if (auto node = uiHandler.TryGetPointer(); node && node->IsBaseOf<MouseEventHandlerNode>()
			&& static_cast<MouseEventHandlerNode*>(node)->pressedInScissor) {
			auto handler = uiHandler.Lock();
			if (!IsUIInputAllowed(node)) CancelUIMouseHandler();
			else static_cast<MouseEventHandlerNode*>(node)->OnMouseMove();
			return;
		}

		CollectUIMouseTargets();
		bool handled = false;
		for (auto& w : tmpWNodes) {
			if (!w || !IsUIInputAllowed(w.TryGetPointer())) continue;
			if (!w->PosInScissor(mousePos)) continue;
			if (w->OnMouseMove()) {
				handled = true;
				break;
			}
		}

		// cleanup
		tmpWNodes.Clear();
		// Continue an existing drag when crossing a control that consumes hover.
		if ((!handled || gameMouseButtons) && !GameInputBlocked()) OnMouseMove();
	}

	void GameBase::HandleMouseButtonPressed(int32_t idx, int32_t mods) {
		UpdateUILayout();
		bool handled = GameInputBlocked();
		// Known issue: macOS may send duplicate messages when a button toggles fullscreen.
		auto keyboardHandler = GetUIKeyboardHandler();
		auto keyboardFocusVersion = uiKeyboardFocusVersion;
		if (keyboardHandler && !keyboardHandler->PosInArea(mousePos)) {
			SetUIKeyboardHandler({});
		}
		CollectUIMouseTargets();

		bool allowedPress = !ActiveUIModal(*this);
		// try dispatch
		for (auto& w : tmpWNodes) {
			if (!w || !IsUIInputAllowed(w.TryGetPointer())) continue;
			if (!w->PosInScissor(mousePos)) continue;
			auto target = w.Lock();
			allowedPress = true;
			for (auto ancestor = target->parent.Lock(); ancestor;) {
				auto next = ancestor->parent.Lock();
				ancestor->OnDescendantMouseDown();
				ancestor = std::move(next);
			}
			if (!IsUIInputAllowed(target.pointer)) continue;
			if (target->OnMouseDown(idx)) {
				handled = true;
				// A callback may move focus away and then restore the original control.
				if (keyboardHandler && target.pointer != keyboardHandler.pointer
					&& uiKeyboardFocusVersion == keyboardFocusVersion
					&& uiKeyboardHandler.TryGetPointer() == keyboardHandler.pointer) {
					SetUIKeyboardHandler({});
				}
				break;
			}
		}

		// cleanup
		tmpWNodes.Clear();

		// update mouse state
		if (allowedPress) mouse[idx].Press();
		if (!handled && !GameInputBlocked()) {
			gameMouseButtons |= 1u << idx;
			OnMouseDown(idx, mods);
		}
	}

	void GameBase::HandleMouseButtonReleased(int32_t idx) {
		UpdateUILayout();
		// Once() may have consumed the polling state since the press.
		auto bit = 1u << idx;
		bool gamePress = (gameMouseButtons & bit) != 0;
		if (!gamePress && !mouse[idx]) return;
		mouse[idx].Release();
		if (gamePress) {
			gameMouseButtons &= ~bit;
			if (GameInputBlocked()) CancelGameMouse();
			else OnMouseUp(idx);
			return;
		}
		auto handler = uiHandler.Lock();
		if (handler && handler->IsBaseOf<MouseEventHandlerNode>()) {
			auto target = static_cast<MouseEventHandlerNode*>(handler.pointer);
			if (IsUIInputAllowed(target)) target->OnMouseUp(idx);
			else if (target->pressedInScissor) CancelUIMouseHandler();
		}
	}

	void GameBase::CancelGameMouse() {
		// A later physical release must not be routed to a newly focused UI control.
		for (int i = 0; i <= GLFW_MOUSE_BUTTON_LAST; ++i) {
			if (gameMouseButtons & (1u << i)) mouse[i].Release();
		}
		gameMouseButtons = 0;
		OnMouseCancel();
	}

	void GameBase::HandleMouseCancel() {
		for (int i = 0; i <= GLFW_MOUSE_BUTTON_LAST; ++i) mouse[i].Release();
		CancelUIMouseHandler();
		CancelGameMouse();
	}

	void GameBase::HandleMouseLeave() {
		mouseInWindow = false;
		OnMouseLeave();
	}

	void GameBase::HandleMouseWheel(double xoffset, double yoffset) {
		UpdateUILayout();
		if (yoffset > 0) {
			mouse[GLFW_MOUSE_BUTTON_LAST + 1].Press();
			wheelTimeouts[0] = time + 0.05f;
		}
		else if (yoffset < 0) {
			mouse[GLFW_MOUSE_BUTTON_LAST + 2].Press();
			wheelTimeouts[1] = time + 0.05f;
		}
		if (xoffset > 0) {
			mouse[GLFW_MOUSE_BUTTON_LAST + 3].Press();
			wheelTimeouts[2] = time + 0.05f;
		}
		else if (xoffset < 0) {
			mouse[GLFW_MOUSE_BUTTON_LAST + 4].Press();
			wheelTimeouts[3] = time + 0.05f;
		}
		OnMouseWheel(xoffset, yoffset);
	}

	void GameBase::HandleKeyboardPressed(int32_t idx) {
		keyboard[idx].Press();
	}

	void GameBase::HandleKeyboardReleased(int32_t idx) {
		keyboard[idx].Release();
	}

	void GameBase::SetUIKeyboardHandler(Weak<MouseEventHandlerNode> handler_) {
		if (handler_ && !IsUIInputAllowed(handler_.TryGetPointer())) handler_.Reset();
		if (uiKeyboardHandler.h == handler_.h) return;
		UIHoverCacheSuspension hoverScope(*this);
		auto previous = uiKeyboardHandler.Lock();
		uiKeyboardHandler = std::move(handler_);
		++uiKeyboardFocusVersion;
		uiKeyboardRoot.Reset();
		if (auto current = uiKeyboardHandler.Lock()) {
			Shared<Node> root = current;
			while (auto p = root->parent.Lock()) {
				root = std::move(p);
			}
			uiKeyboardRoot = WeakFromThis(root.pointer);
		}
		// Publish the new handler before user code, which may change focus again.
		if (previous) previous->OnKeyboardFocusLost();
	}

	Shared<MouseEventHandlerNode> GameBase::GetUIKeyboardHandler() {
		auto handler = uiKeyboardHandler.Lock();
		if (!handler) {
			uiKeyboardHandler.Reset();
			uiKeyboardRoot.Reset();
			return {};
		}
		bool valid = bool(handler->parent) && bool(uiKeyboardRoot) && IsUIInputAllowed(handler.pointer);
		Shared<Node> current = handler;
		while (valid) {
			if (!current->IsShown() || !current->enabled) {
				valid = false;
				break;
			}
			auto p = current->parent.Lock();
			if (!p) {
				valid = !current->parent.h && current.pointer == uiKeyboardRoot.TryGetPointer();
				break;
			}
			auto index = current->indexAtParentChildren;
			if (index < 0 || index >= p->children.len || p->children[index].pointer != current.pointer) {
				valid = false;
				break;
			}
			current = std::move(p);
		}
		if (!valid) {
			SetUIKeyboardHandler({});
			return {};
		}
		return handler;
	}

	void GameBase::ShowConsole() {
		if (!console) return;
		console->Show();
		CancelGameMouse();
	}

	void GameBase::HideConsole() {
		if (console) console->Hide();
	}

	void GameBase::ToggleConsole() {
		if (!console) return;
		if (console->visible) console->Hide();
		else ShowConsole();
	}

    void GameBase::UpdateFPSOverlay() {
        if (!showFPS) {
            if (fpsOverlay) fpsOverlay->sampleStart = 0;
            return;
        }
        if (!fpsOverlay) {
            constexpr auto chars = U"FPS HDR VSYNC LIMIT:ON OFF 0123456789-"sv;
            auto font = uiDefaults.font;
            if (!font || !std::all_of(chars.begin(), chars.end(), [&](char32_t c) { return font->Get(c); })) {
#ifdef _WIN32
                font.Emplace()->FillSystemFont(24, chars, L"Consolas");
#else
                return;
#endif
            }
            fpsOverlay = std::make_unique<FPSOverlay>();
            fpsOverlay->text.bmf = std::move(font);
            fpsOverlay->text.fontSize = 20;
            fpsOverlay->text.pos = { 16, 12 };
            fpsOverlay->text.anchor = 0;
        }
        auto& overlay = *fpsOverlay;
        auto now = PlatformTime();
        if (!overlay.sampleStart) {
            overlay.SetValue(-1);
            overlay.sampleStart = now;
            overlay.frames = 0;
        } else {
            ++overlay.frames;
            auto elapsed = now - overlay.sampleStart;
            if (elapsed >= .25) {
                auto fps = static_cast<int32_t>(std::lround(overlay.frames / elapsed));
                overlay.SetValue(fps);
                overlay.frames = 0;
                overlay.sampleStart = now;
            }
        }
    }

    void GameBase::DrawFPSOverlay() {
        if (!showFPS || !fpsOverlay) return;
        // Overlay rendering starts from a known 2D state, including after custom 3D renderers.
        ShaderEnd();
        DXBindBackBuffer();
        Viewport();
        DX12SetDepth(false, false);
        DXSetScissorEnabled(false);
        auto previousBlend = blend;
        blend = { BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add };
        DXSetBlend(blend);
        *Quad().Alloc(whiteTex.tex.pointer, 1, QuadMode::Normal, QuadAnchorMode::TopLeft) = fpsOverlay->background;
        fpsOverlay->text.DrawCached();
        ShaderEnd();
        blend = previousBlend;
        DXSetBlend(blend);
    }

	void GameBase::HandleKey(int32_t key_, int32_t action_, int32_t mods_) {
		if (key_ < 0 || key_ > GLFW_KEY_LAST) return;
		UpdateUILayout();
		if (consoleToggleKey && key_ == consoleToggleKey) {
			constexpr int32_t modifierMask{ GLFW_MOD_CONTROL | GLFW_MOD_SHIFT | GLFW_MOD_ALT | GLFW_MOD_SUPER };
			bool matchesMods = (mods_ & modifierMask) == consoleToggleMods;
			if (consoleToggleDown || (action_ == GLFW_PRESS && matchesMods)) {
				// Consume the entire shortcut, even if its modifiers are released first.
				if (action_ == GLFW_PRESS && !consoleToggleDown) {
					consoleToggleDown = true;
					ToggleConsole();
				}
				else if (action_ == GLFW_RELEASE) {
					consoleToggleDown = false;
				}
				return;
			}
		}
		if (defaultFPSKey && key_ == defaultFPSKey) {
			if (action_ == GLFW_PRESS) showFPS = !showFPS;
			return;
		}
		if (defaultCaptureKey && key_ == defaultCaptureKey) {
			if (action_ == GLFW_PRESS) {
				captureRequested = true;
			}
			return;
		}
		if (defaultVSyncKey && key_ == defaultVSyncKey) {
			if (action_ == GLFW_PRESS && rendererReady) {
				outputConfig.vsync = !DXGetOutputInfo().vsync;
				DXSetVSync(outputConfig.vsync);
				reportOutputChange = true;
			}
			return;
		}
		if (defaultFrameLimitKey && key_ == defaultFrameLimitKey) {
			if (action_ == GLFW_PRESS && rendererReady) {
				auto rate = DXGetOutputInfo().maxFrameRate;
				if (rate > 0.f) resumeFrameRate = rate;
				outputConfig.maxFrameRate = rate > 0.f ? 0.f : resumeFrameRate;
				DXSetMaxFrameRate(outputConfig.maxFrameRate);
				reportOutputChange = true;
			}
			return;
		}
		if (defaultHDRKey && key_ == defaultHDRKey) {
			if (action_ == GLFW_PRESS && rendererReady) {
				auto info = DXGetOutputInfo();
				// Auto follows the current monitor. Explicit requests may still be pending or using SDR fallback.
				bool hdr = info.requested == DXOutputMode::Auto ? info.hdrActive : info.requested == DXOutputMode::HDR;
				outputConfig.mode = hdr ? DXOutputMode::SDR : DXOutputMode::HDR;
				DXSetOutputMode(outputConfig.mode);
				reportOutputChange = true;
			}
			return;
		}
		auto handler = GetUIKeyboardHandler();
		bool handled = handler && handler->OnKey(key_, action_, mods_);
		if (action_ == GLFW_RELEASE || handled) {
			HandleKeyboardReleased(key_);
		}
		else if (action_ == GLFW_PRESS) {
			HandleKeyboardPressed(key_);
		}
		if (!handled && action_ != GLFW_RELEASE && keyboard[key_] && !GameInputBlocked()) {
			OnKeyDown(key_, mods_, action_ == GLFW_REPEAT);
		}
	}

	void GameBase::HandleChar(char32_t c_) {
		UpdateUILayout();
		if (auto handler = GetUIKeyboardHandler()) {
			handler->OnChar(c_);
		}
	}

	void GameBase::HandleJoystickConnected(int jid) {
        for (auto const& existing : joys) if (existing.jid == jid) return;
		auto& joy = joys.Emplace();
		joy.Init(&time);
		joy.jid = jid;
		if (auto s = GamepadName(jid)) joy.name = s;
	}

	void GameBase::HandleJoystickDisconnected(int jid) {
		for (int i = 0; i < joys.len; ++i) {
			if (joys[i].jid == jid) {
				joys.RemoveAt(i);
				break;
			}
		}
	}

	void GameBase::UpdateUILayout() {
		// Layout callbacks may dispatch input or recursively request synchronization.
		if (updatingUILayout) return;
		if (uiLayoutUpdates.Empty() && uiWindowParents.Empty() && !uiHandler && !uiKeyboardHandler) return;
		updatingUILayout = true;
		auto guard = MakeScopeGuard([&] { updatingUILayout = false; });
		UIHoverCacheSuspension hoverScope(*this);
		// Resolve the cutoff before descendants synchronize their own layout,
		// including virtualized log rows and popups attached outside the window.
		for (auto i = uiWindowParents.len - 1; i >= 0; --i) {
			auto parent = uiWindowParents[i].TryGetPointer();
			if (!parent || !parent->UpdateWindowCulling()) uiWindowParents.SwapRemoveAt(i);
		}
		if (uiHandler && uiHandler->IsCulledInTree()) CancelUIMouseHandler();
		if (uiKeyboardHandler && uiKeyboardHandler->IsCulledInTree()) SetUIKeyboardHandler({});
		if (uiLayoutUpdates.Empty()) return;
		// Keep weak references alive, but verify the live slot before each callback:
		// a preceding LogView refresh may suspend a whole subtree or reuse its slots.
		auto pending = uiLayoutUpdates.Clone();
		for (int32_t i = 0; i < pending.len; ++i) {
			if (i >= uiLayoutUpdates.len || uiLayoutUpdates[i].h != pending[i].h) continue;
			if (auto node = pending[i].Lock()) node->UpdateLayout();
			else uiLayoutUpdates[i].Reset();
		}
		// Layout callbacks can change other views or attach new ones. Finalize
		// their draw order only after all callbacks have finished.
		for (auto& weak : uiLayoutUpdates) {
			if (auto view = weak.TryGetPointer(); view && view->viewDrawListDirty) {
				view->RebuildViewDrawList();
				view->viewDrawListDirty = false;
			}
		}
	}

	void GameBase::UpdateUI() {
		UIHoverCacheSuspension hoverScope(*this);
		UpdateUILayout();
		uiCursor = uiCursor_arrow;
		for (int32_t i = uiAutoUpdates.len - 1; i >= 0; --i) {
			if (i >= uiAutoUpdates.len) continue;
			auto w = uiAutoUpdates[i];
			auto o = w.Lock();
			if (o && ActiveUIModal(*this) && !IsUIInputAllowed(o.pointer)) continue;
			// Derived controls may override Update even with an inherited typeId.
			// Only the exact built-in ScrollView has audited mutation boundaries.
			auto reuseHover = o && typeid(*o.pointer) == typeid(ScrollView);
			if (!reuseHover) uiHoverCacheValid = false;
			uiHoverCacheEnabled = reuseHover;
			// Callbacks may suspend or replace registrations, or release this node.
			auto remove = !o || o->Update();
			uiHoverCacheEnabled = false;
			if (!reuseHover) uiHoverCacheValid = false;
			if (remove && i < uiAutoUpdates.len && uiAutoUpdates[i].h == w.h) {
				uiAutoUpdates.SwapRemoveAt(i);
			}
		}
		UpdateUILayout();
	}

	void GameBase::BaseUpdate() {
		// Check for sound device problems.
		if (sound.Update()) {
			OnSoundDeviceReset();
		}
		GetUIKeyboardHandler();
		UpdateUI();

		// Update the state of all joysticks.
        GamepadPoll();
        for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
            bool present = GamepadPresent(jid);
            int index = -1;
            for (int32_t i = 0; i < joys.len; ++i) {
                if (joys[i].jid == jid) {
                    index = i;
                    break;
                }
            }
            if (present && index < 0) {
                HandleJoystickConnected(jid);
            }
            else if (!present && index >= 0) {
                HandleJoystickDisconnected(jid);
            }
        }
        for (int32_t k = 0; k < joys.len; ++k) {
            auto& j = joys[k];
            GamepadState gs;
            if (GamepadGetState(j.jid, gs)) {
                // ABXY SELECT START ....
                for (auto i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; i++) {
                    auto& jb = j.btns[i];
                    if (gs.buttons[i]) {
                        if (!jb) jb.Press();
                    }
                    else {
                        jb.Release();
                    }
                }
                // LEFT JOY & RIGHT JOY
                for (auto i = 0; i < GLFW_GAMEPAD_AXIS_LAST - 1; i++) {
                    auto v = gs.axes[i];
                    j.axes[i] = std::abs(v) < 0.08f ? 0.f : v;
                }
                // LT & RT
                for (auto i = GLFW_GAMEPAD_AXIS_LAST - 1; i <= GLFW_GAMEPAD_AXIS_LAST; i++) {
                    auto v = gs.axes[i];
                    j.axes[i] = v < -0.9f ? -1.f : v;
                }
                // LT -> L2, RT -> R2
                if (j.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > -0.5f) {
                    j.btns[GLFW_GAMEPAD_BUTTON_LEFT_THUMB].Press();
                }
                else {
                    j.btns[GLFW_GAMEPAD_BUTTON_LEFT_THUMB].Release();
                }
                if (j.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > -0.5f) {
                    j.btns[GLFW_GAMEPAD_BUTTON_RIGHT_THUMB].Press();
                }
                else {
                    j.btns[GLFW_GAMEPAD_BUTTON_RIGHT_THUMB].Release();
                }
            }
            else {
                j.ClearValues();
            }
        }

		// Combine the joystick states into joy.
		if (joys.len) {

			// ABXY SELECT START ....
			for (auto i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; i++) {
				auto& jb = joy.btns[i];

				bool pressed = false;
				for (int32_t k = 0; k < joys.len; ++k) {
					if (joys[k].btns[i]) {
						pressed = true;
						break;
					}
				}

				if (jb && !pressed) {
					jb.Release();
				}
				else if (!jb && pressed) {
					jb.Press();
				}
			}
			// LEFT JOY & RIGHT JOY & LT & RT
			for (auto i = 0; i <= GLFW_GAMEPAD_AXIS_LAST; i++) {
				float maxVal{};
				for (int32_t k = 0; k < joys.len; ++k) {
					auto& v = joys[k].axes[i];
					if (std::abs(v) > std::abs(maxVal)) {
						maxVal = v;
					}
				}
				joy.axes[i] = maxVal;
			}
		}
		else {
			joy.ClearValues();
		}

		// timeout
		for (int32_t i = 0; i < 4; ++i) {
			if (time < wheelTimeouts[i]) {
				mouse[GLFW_MOUSE_BUTTON_LAST + 1 + i].Press();
			}
			else {
				mouse[GLFW_MOUSE_BUTTON_LAST + 1 + i].Release();
			}
		}
	}



	int32_t GameBase::Run() {
		running = true;
		startupError.clear();
		startupStage = "audio";
		sound.Init();

#ifdef WIN32
		SetConsoleOutputCP(CP_UTF8);
		timeBeginPeriod(1);
		timerPeriodActive = true;
		eventForDelay = CreateEventW(nullptr, FALSE, FALSE, nullptr);
#endif

		ResetPlatformTime();
		for (auto& o : keyboard) o.globalTime = &time;
		for (auto& o : mouse) o.globalTime = &time;
		joy.Init(&time);

		auto currDir = std::filesystem::absolute("./").u8string();
		rootPath = ToSearchPath((std::string&)currDir);
		searchPaths.clear();
		searchPaths.push_back(rootPath);

		uiGrid.Init(64, 128);	// 8k

		startupStage = "game data";
		Init();	// Call the user-provided function.

		SystemWindowCallbacks callbacks;
		callbacks.focus = [this](bool focused_) {
			focused = focused_;
			if (!focused) SetUIKeyboardHandler({});
			OnFocus(focused);
		};
		callbacks.resize = [this](int width, int height) {
			pendingWidth = width;
			pendingHeight = height;
			pendingResize = true;
			minimized = width == 0 || height == 0;
			isResizing = true;
		};
		callbacks.key = [this](int key, int, int action, int mods) {
			if (key == GLFW_KEY_ENTER && action == GLFW_PRESS && (mods & GLFW_MOD_ALT)) {
				if (isFullScreen) SetWindowMode();
				else SetBorderlessMode();
				OnResize(true);
				return;
			}
			HandleKey(key, action, mods);
		};
		callbacks.keyRepeat = [this](int key, int, int mods) { HandleKey(key, GLFW_REPEAT, mods); };
		callbacks.character = [this](char32_t c) { HandleChar(c); };
		callbacks.mouseButton = [this](int button, int action, int mods) {
			if (action == GLFW_RELEASE) HandleMouseButtonReleased(button);
			else if (action == GLFW_PRESS) HandleMouseButtonPressed(button, mods);
		};
		callbacks.mouseMove = [this](double x, double y) {
			HandleMouseMove(XY{ float(x), float(y) });
		};
		callbacks.mouseLeave = [this] { HandleMouseLeave(); };
		callbacks.mouseCancel = [this] { HandleMouseCancel(); };
		callbacks.wheel = [this](double x, double y) { HandleMouseWheel(x, y); };
		callbacks.refresh = [this] {
			ApplyPendingWindowResize();
			if (rendererReady && !inLoop && !minimized) Loop(true);
		};
		callbacks.deviceChange = [] { GamepadDeviceChanged(); };

		startupStage = "window creation";
		wnd = new SystemWindow();
		SystemWindowDesc desc;
		desc.width = (int)windowSize.x;
		desc.height = (int)windowSize.y;
		desc.minWidth = (int)minSize.x;
		desc.minHeight = (int)minSize.y;
		desc.title = title;
		desc.visible = !hiddenWindow;
		desc.disableIME = imeDisabled;
		if (!wnd->Create(desc, std::move(callbacks))) {
			startupError = std::format("SystemWindow::Create failed (Win32 error {}: {})", wnd->LastError(),
#ifdef _WIN32
                Win32ErrorText(wnd->LastError())
#else
                "unknown platform error"
#endif
            );
			delete wnd;
			wnd = {};
			return __LINE__;
		}
		// SystemWindow creation suppresses callbacks, including the initial focus event.
		focused = wnd->Focused();
		callbacksReady = true;
		if (imeDisabled) DisablePlatformIME();
		if (autoFullScreen) SetFullScreenMode();

		auto client = wnd->ClientSize();
		if (client.width <= 0 || client.height <= 0) {
			startupError = std::format("Window client area is invalid ({}x{})", client.width, client.height);
			return __LINE__;
		}
		windowSize = { (float)client.width, (float)client.height };
		ResizeCalc();
		outputConfig.clearColor = clearColor;
		HRESULT deviceStatus = S_OK;
		try {
			auto shutdown = MakeScopeGuard([&] {
				rendererReady = false;
				ShutdownCapture();
				deviceStatus = DXShutdown();
			});
			startupStage = "Direct3D 12 initialization";
			if (!DXInit(wnd->NativeHandle(), int(windowSize.x), int(windowSize.y), outputConfig)) {
				startupError = DXGetInitError();
				if (startupError.empty()) startupError = std::format("{} initialization failed", DXName);
				return __LINE__;
			}
			rendererReady = true;
			DXSetScissorEnabled(false);
			Viewport();
			BlendFunc();

			if (!GamepadInit(wnd->NativeHandle())) {
				printf("GamepadInit warning: %s\n", GamepadDiagnostics());
			}
			for (auto jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
				if (GamepadPresent(jid)) HandleJoystickConnected(jid);
			}

			startupStage = "game graphics and resources";
			// Initialize embedded resources.
			embed.png_numbers = xx::LoadTexture(embeds::png::numbers);
			RGBA8 white = RGBA8_White;
			whiteTex = MakeShared<Texture>(xx::LoadTexture(&white, 1, 1, TextureFormat::RGBA8));
			uiColorPickerFrames = GetColorPickerFrames();

			// init shaders
			shaderQuad.Init();
			shaderQuadSimple.Init();
			shaderQuadGoldenRays.Init();
			shaderCRT.Init();
			shaderFillGap.Init();
			shaderShockWave.Init();
			shaderQuadLight.Init();
			shaderSpine.Init();
			shaderTexVert.Init();
			shaderLine.Init();
			shaderNumbers.Init();
			shaderHPBar.Init();
			shaderTiled.Init();
			shaderTiledEx.Init();

			DXPresent();
#ifdef _WIN32
			if (autoLoadSysFont) {
				assert(!uiDefaults.font);
				uiDefaults.font.Emplace()->FillSystemFont(128, sysFontChars.empty() ? cDefaultSysFontChars : std::u32string_view{ sysFontChars });
			}
#endif
			GfxInit();
			time = (float)PlatformTime();
			delta = 0.001f;
			while (running && wnd && !wnd->ShouldClose()) {
				isResizing = false;
				wnd->PollEvents();
				ApplyPendingWindowResize();
				if (!wnd->Minimized()) Loop(false);
				else if (running && !wnd->ShouldClose()) {
					// No Present to pace the loop. Wake immediately for restore/close.
#ifdef _WIN32
					MsgWaitForMultipleObjectsEx(0, nullptr, 16, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
#else
					SleepSecs(.016);
#endif
				}
			}
			if (SUCCEEDED(DXGetDevice()->GetDeviceRemovedReason())) OnExit();
		} catch (...) {
			// Only a confirmed device removal turns a rendering error into a process exit code.
			if (SUCCEEDED(deviceStatus)) throw;
		}
		if (FAILED(deviceStatus) && startupError.empty()) {
			startupStage = "Direct3D 12 runtime";
			startupError = std::format("D3D12 device was removed (HRESULT 0x{:08X})", UINT(deviceStatus));
		}
		return deviceStatus;
	}

    void GameBase::ApplyPendingWindowResize() {
        if (!pendingResize) return;
        pendingResize = false;
        if (pendingWidth <= 0 || pendingHeight <= 0) {
            minimized = true;
            return;
        }
        minimized = false;
        windowSize = { (float)pendingWidth, (float)pendingHeight };
        ResizeCalc();
        if (rendererReady) DXResize(pendingWidth, pendingHeight);
        Viewport();
        OnResize(false);
        if (console) console->OnResize();
    }

	void GameBase::Loop(bool fromEvent) {
        static unsigned loopCount{};
        auto traceLoop = loopCount < 3;
        if (traceLoop) {
            XX_LOG_ERROR_TRACE(std::format("TRACE Loop enter #{} fromEvent={} minimized={} rendererReady={} window={}x{}",
                loopCount + 1, fromEvent ? 1 : 0, minimized ? 1 : 0, rendererReady ? 1 : 0,
                static_cast<int>(windowSize.x), static_cast<int>(windowSize.y)));
        }
        ++loopCount;
        if (inLoop || minimized || !rendererReady) return;
        inLoop = true;
        DXRefreshOutput();
        if (reportOutputChange) {
            reportOutputChange = false;
            auto info = DXGetOutputInfo();
            CoutN("VSync=", info.vsync ? "on" : "off", " output=", DXOutputModeName(info.requested),
                " active=", info.hdrActive ? "HDR" : "SDR", " status=", info.status,
                " FrameLimit=", info.maxFrameRate > 0.f ? std::format("{}", info.maxFrameRate) : "off");
        }
        Clear(clearColor);
        BlendFunc();

        drawVerts = {};
        drawCall = {};

        BaseUpdate();
        Update();
        if (console) console->Update();
        UpdateUILayout();
        UpdateFPSOverlay();
        Draw();
        if (console) console->Draw();       // in-game console, above the scene
        DrawFPSOverlay();
        SetMousePointerVisible(uiCursorVisible && !uiCursor.tex);
        if (uiCursorVisible && uiCursor.tex && mouseInWindow) {
            Quad().DrawFrame(uiCursor, mousePos, std::max(1.f, scale) * uiCursorScale);
        }
        ShaderEnd();
        if (traceLoop) {
            XX_LOG_ERROR_TRACE(std::format("TRACE Loop after ShaderEnd drawCall={} drawVerts={} shader={}",
                drawCall, drawVerts, reinterpret_cast<std::uintptr_t>(shader)));
        }
        ExecuteDelayUpdates();

        drawFPSTimePool += delta;
        ++drawFPS;
        if (drawFPSTimePool >= 1.f) {
            Stat();
            drawFPSTimePool = {};
            drawFPS = {};
        }

        if (captureRequested) {
            captureRequested = false;
            RequestAsyncCapture({}, captureCopyToClipboard);
        }

        DXPresent();
        PollAsyncCapture();
        if (!fromEvent) Delay();

        auto newTime = (float)PlatformTime();
        delta = newTime - time;
        time = newTime;
        inLoop = false;
	}

}
