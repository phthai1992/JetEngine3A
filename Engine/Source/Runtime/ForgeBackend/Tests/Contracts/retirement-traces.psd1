@{
    # Introduced as durable scenario inputs before T067 supplies production
    # recording-use/fence primitives. These do not count as executed acceptance.
    Cases=@(
        @{Id='recorded-release';Events=@('create','acquire','record','invalidate','assert-pinned','discard','assert-retired')}
        @{Id='submitted-release';Events=@('create','acquire','record','submit','invalidate','assert-pinned','fence-complete','assert-retired')}
        @{Id='ambiguous-submit';Events=@('acquire','record','ambiguous-submit','assert-device-failed','assert-no-early-free')}
        @{Id='native-acquire-discard';Events=@('acquire-native-image','discard','assert-acquire-obligation-resolved')}
    )
}
