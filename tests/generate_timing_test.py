# 时序测试生成器：仅替换输入、时钟、显示和存盘；保留正式游戏循环与更新逻辑。
from pathlib import Path
root=Path(__file__).parent
s=(root.parent/'snake.c').read_text(encoding='utf-8')
def replace_func(s,name,new):
    import re
    m=re.search(r'^static [^\n]*\b'+name+r'\([^\n]*\)\s*\{',s,re.M)
    assert m,name
    start=m.start(); b=s.index('{',m.start()); depth=1; i=b+1
    while depth:
        if s[i]=='{':depth+=1
        elif s[i]=='}':depth-=1
        i+=1
    return s[:start]+new+s[i:]
prefix=r'''
static unsigned long long fake_now;
static int event_at[2000], event_key[2000], event_count, event_pos;
static int input_cost;
static int sim_modes, tick_count, tick_time[30], tick_x[30], tick_y[30];
static int final_steps, final_x, final_y, final_score, final_status, final_reason, final_age, final_turns;
'''
s=prefix+s
s=replace_func(s,'now_ms','static unsigned long long now_ms(void) { return fake_now; }')
s=replace_func(s,'read_key_wait',r'''static int read_key_wait(int ms) {
    unsigned long long end=fake_now+(unsigned int)ms;
    if(event_pos<event_count&&(unsigned int)event_at[event_pos]<=end){
        if(fake_now<(unsigned int)event_at[event_pos])fake_now=(unsigned int)event_at[event_pos];
        fake_now+=(unsigned int)input_cost;
        return event_key[event_pos++];
    }
    fake_now=end;
    if(fake_now>10000){fputs("simulation stalled\n",stderr);exit(7);}
    return -1;
}''')
s=replace_func(s,'draw_game','static void draw_game(const Game *g) { (void)g; }')
s=replace_func(s,'settle_screen',r'''static void settle_screen(const Game *g) {
 final_steps=g->steps;final_x=g->body[0].x;final_y=g->body[0].y;final_score=g->score;
 final_status=g->status;final_reason=g->reason;final_age=g->food_age;
}''')
s=replace_func(s,'offer_optional_modes',r'''static int offer_optional_modes(Game *g) {
 restore_modes(g,(unsigned int)sim_modes);return 1;
}''')
s=replace_func(s,'save_score','static void save_score(const Game *g) { (void)g; }')
s=replace_func(s,'save_replay','static void save_replay(const TurnList *list, const Game *g) { final_turns=list->count;(void)g; }')
s=s.replace('static int step_game(Game *g,','static int real_step_game(Game *g,',1)
pos=s.index('static int bfs_direction(')
s=s[:pos]+r'''
static int step_game(Game *g,int has,Direction d,History *h,TurnList *r){
 int result=real_step_game(g,has,d,h,r);
 if(tick_count<30){tick_time[tick_count]=(int)fake_now;tick_x[tick_count]=g->body[0].x;tick_y[tick_count]=g->body[0].y;}
 ++tick_count;return result;
}
'''+s[pos:]
s=s.replace('int main(void) {','int snake_app_main(void) {')
s+=r'''
static int pass,fail;
#define CHECK(name,x) do{if(x){++pass;printf("PASS %s\n",name);}else{++fail;printf("FAIL %s steps=%d ticks=%d final=%d,%d\n",name,final_steps,tick_count,final_x,final_y);}}while(0)
static void reset(int mode){fake_now=0;input_cost=0;event_count=event_pos=tick_count=0;sim_modes=mode;}
static void event(int t,int k){event_at[event_count]=t;event_key[event_count++]=k;}
static void run(void){play_one("maps/training.snake");}
int main(void){
 reset(0);for(int t=10;t<=290;t+=10)event(t,'Z');event(901,'Q');run();
 CHECK("invalid_key_flood_does_not_accelerate",tick_count==3&&tick_time[0]==300&&tick_time[1]==600&&tick_time[2]==900&&final_steps==3);
 reset(0);event(10,'A');event(20,'Z');event(40,'s');event(50,'W');event(60,'D');event(301,'Q');run();
 CHECK("first_legal_turn_reverse_invalid_ignored",tick_count==1&&tick_time[0]==300&&final_x==3&&final_y==2&&final_turns==1);
 reset(0);event(10,'D');event(20,'S');event(301,'Q');run();
 CHECK("same_direction_is_not_a_turn",final_y==2&&final_x==3);
 reset(0);event(100,'P');event(150,'S');event(700,'P');event(999,'Q');run();
 CHECK("pause_resume_waits_full_interval",tick_count==0&&final_steps==0&&final_x==3&&final_y==1);
 reset(0);event(100,'P');event(150,'S');event(700,'P');event(1001,'Q');run();
 CHECK("paused_turn_is_discarded",tick_count==1&&tick_time[0]==1000&&final_x==4&&final_y==1);
 reset(0);event(100,'P');event(150,'Q');run();CHECK("Q_while_paused",tick_count==0&&final_status==GAME_QUIT&&final_reason==END_QUIT);
 reset(32);for(int t=10;t<=300;t+=10)event(t,'U');event(301,'Q');run();
 CHECK("empty_undo_does_not_starve_tick",tick_count==1&&tick_time[0]==300&&final_steps==1);
 reset(32);input_cost=1;for(int i=0;i<350;i++)event(0,'U');event(351,'Q');run();
 CHECK("continuous_empty_undo_backlog_cannot_stop_clock",tick_count>=1&&tick_time[0]==300);
 reset(32);event(10,'S');event(350,'U');event(649,'Q');run();
 CHECK("successful_undo_does_not_immediately_step",tick_count==1&&final_steps==0&&final_x==3&&final_y==1&&final_turns==0);
 reset(32);event(10,'S');event(350,'U');event(651,'Q');run();
 CHECK("undo_rearms_timer_and_trims_turns",tick_count==2&&tick_time[1]==650&&final_steps==1&&final_x==4&&final_y==1&&final_turns==0);
 reset(4);event(650,'P');event(1500,'P');event(1801,'Q');run();
 CHECK("special_food_does_not_age_while_paused",final_steps==3&&final_age==1&&final_score==10&&tick_time[2]==1800);
 reset(0);event(301,'Q');run();CHECK("restart_restores_map",final_steps==1&&final_score==0&&final_x==4&&final_y==1);
 printf("UI RESULT passed=%d failed=%d\n",pass,fail);return fail?1:0;
}
'''
(root/'test_timing.c').write_text(s,encoding='utf-8')
