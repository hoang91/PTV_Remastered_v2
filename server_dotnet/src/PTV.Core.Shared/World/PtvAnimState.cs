namespace Ptv.Shared.World
{
    public enum PtvAnimState : byte
    {
        Idle = 0,
        Walk = 1,
        Run = 2,
        Attack = 3,
        Skill = 4,
        Hit = 5,
        Death = 6,
        Sit = 7
    }

    public enum PtvCharacterClass : byte
    {
        Fighter = 1,
        Mechanician = 2,
        Archer = 3,
        Pikeman = 4,
        Atalanta = 5,
        Knight = 6,
        Magician = 7,
        Priestess = 8,
        Assassin = 9,
        Shaman = 10
    }
}
